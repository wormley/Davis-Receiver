#include "wifi_manager.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "app_state.h"
#include "config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "lwip/inet.h"
#include "lwip/ip4_addr.h"
#include "lwip/sockets.h"
#include "settings.h"
#include "uart_log.h"

WifiManager wifi_manager;
static WifiManager *manager_instance = nullptr;

namespace {
void copy_string(char *destination, size_t capacity, const char *source) {
    if (capacity == 0) return;
    snprintf(destination, capacity, "%s", source == nullptr ? "" : source);
}
}

bool WifiManager::init() {
    manager_instance = this;
    heltec_settings_load();
    const HeltecSettings &settings = heltec_settings();
    credential_count_ = 0;
    for (size_t i = 0; i < 3; ++i) {
        if (settings.ssid[i][0] == '\0') continue;
        copy_string(credentials_[credential_count_].ssid,
                    sizeof(credentials_[credential_count_].ssid), settings.ssid[i]);
        copy_string(credentials_[credential_count_].psk,
                    sizeof(credentials_[credential_count_].psk), settings.psk[i]);
        credentials_[credential_count_].open = settings.psk[i][0] == '\0';
        credential_count_++;
    }
    copy_string(weewx_ip_, sizeof(weewx_ip_), settings.weewx_ip);
    weewx_port_ = settings.weewx_port;
    expected_txid_ = settings.expected_txid;
    copy_string(portal_ssid_, sizeof(portal_ssid_), HELTEC_PORTAL_SSID);
    events_ = xEventGroupCreate();
    if (events_ == nullptr) return false;

    ESP_ERROR_CHECK(esp_netif_init());
    sta_netif_ = esp_netif_create_default_wifi_sta();
    ap_netif_ = esp_netif_create_default_wifi_ap();
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                         &event_handler, nullptr, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                         &event_handler, nullptr, nullptr));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    start_http_server();
    publish_status();
    return true;
}

bool WifiManager::start_station(size_t index) {
    if (index >= credential_count_) return false;
    portal_active_ = false;
    connected_ = false;
    current_credential_ = index;
    copy_string(current_ssid_, sizeof(current_ssid_), credentials_[index].ssid);
    current_ip_[0] = '\0';
    publish_status();
    xEventGroupClearBits(events_, connected_bit | failed_bit);

    wifi_config_t config;
    memset(&config, 0, sizeof(config));
    copy_string(reinterpret_cast<char *>(config.sta.ssid), sizeof(config.sta.ssid),
                credentials_[index].ssid);
    copy_string(reinterpret_cast<char *>(config.sta.password), sizeof(config.sta.password),
                credentials_[index].psk);
    config.sta.threshold.authmode = credentials_[index].open ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.pmf_cfg.capable = true;

    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK || esp_wifi_start() != ESP_OK) {
        log_line("WiFi start failed for %s", credentials_[index].ssid);
        return false;
    }
    const EventBits_t bits = xEventGroupWaitBits(events_,
                                                  connected_bit | failed_bit | portal_request_bit,
                                                  pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
    if ((bits & portal_request_bit) != 0) {
        log_line("Portal request interrupted station connection");
        esp_wifi_stop();
        return false;
    }
    if ((bits & connected_bit) != 0 && connected_) {
        failed_attempts_ = 0;
        log_line("WiFi connected to %s at %s", current_ssid_, current_ip_);
        publish_status();
        return true;
    }
    log_line("WiFi failed for %s", credentials_[index].ssid);
    esp_wifi_stop();
    return false;
}

void WifiManager::run() {
    for (;;) {
        const TickType_t now = xTaskGetTickCount();
        if (consume_portal_request()) {
            start_portal(true);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (portal_active_) {
            bool close_portal = false;
            taskENTER_CRITICAL(&portal_mux_);
            if (manual_portal_) {
                // A manual request is a fixed five-minute override, even when
                // a station is available or a portal client has come and gone.
                close_portal = now - manual_started_ >=
                    pdMS_TO_TICKS(manual_portal_duration_ms_);
            } else if (credential_count_ > 0) {
                if (ap_client_seen_) {
                    // Once somebody has used the portal, give them five
                    // minutes after their last disconnect before leaving it.
                    close_portal = ap_sta_count_ == 0 &&
                        now - last_ap_client_change_ >= pdMS_TO_TICKS(HELTEC_PORTAL_INACTIVITY_MS);
                } else {
                    // With no portal user, periodically prove that the station
                    // list has not recovered. A failed pass restarts the AP.
                    close_portal = now - portal_started_ >=
                        pdMS_TO_TICKS(HELTEC_PORTAL_RECHECK_MS);
                }
            }
            taskEXIT_CRITICAL(&portal_mux_);

            if (!close_portal) {
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            stop_portal();
            if (credential_count_ == 0) {
                start_portal();
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            // Try every credential in one pass so the AP is not absent for
            // several normal failover intervals. A new manual request can
            // interrupt this pass and take precedence over automatic restart.
            bool connected_any = false;
            bool manual_interrupted = false;
            const size_t count = credential_count_;
            for (size_t i = 0; i < count; ++i) {
                const size_t index = (current_credential_ + i) % count;
                if (start_station(index)) {
                    current_credential_ = index;
                    connected_any = true;
                    break;
                }
                if (consume_portal_request()) {
                    manual_interrupted = true;
                    break;
                }
            }
            if (manual_interrupted) start_portal(true);
            else if (!connected_any) start_portal();
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (!connected_) {
            if (credential_count_ == 0) {
                start_portal();
            } else if (!start_station(current_credential_)) {
                if (consume_portal_request()) {
                    start_portal(true);
                } else {
                    current_credential_ = (current_credential_ + 1) % credential_count_;
                    failed_attempts_++;
                    if (failed_attempts_ >= credential_count_) {
                        failed_attempts_ = 0;
                        start_portal();
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void WifiManager::request_portal(uint32_t duration_ms) {
    if (duration_ms == 0) duration_ms = HELTEC_PORTAL_MANUAL_MS;
    taskENTER_CRITICAL(&portal_mux_);
    manual_portal_requested_ = true;
    manual_portal_duration_ms_ = duration_ms;
    taskEXIT_CRITICAL(&portal_mux_);
    if (events_ != nullptr) xEventGroupSetBits(events_, portal_request_bit);
}

bool WifiManager::consume_portal_request() {
    bool requested = false;
    taskENTER_CRITICAL(&portal_mux_);
    if (manual_portal_requested_) {
        manual_portal_requested_ = false;
        requested = true;
    }
    taskEXIT_CRITICAL(&portal_mux_);
    if (requested && events_ != nullptr) xEventGroupClearBits(events_, portal_request_bit);
    return requested;
}

void WifiManager::start_portal(bool manual) {
    const TickType_t now = xTaskGetTickCount();
    if (portal_active_) {
        if (manual) {
            taskENTER_CRITICAL(&portal_mux_);
            if (manual_portal_duration_ms_ == 0)
                manual_portal_duration_ms_ = HELTEC_PORTAL_MANUAL_MS;
            manual_portal_ = true;
            manual_started_ = now;
            taskEXIT_CRITICAL(&portal_mux_);
        }
        return;
    }

    uint32_t duration_ms = manual_portal_duration_ms_;
    if (duration_ms == 0) duration_ms = HELTEC_PORTAL_MANUAL_MS;
    taskENTER_CRITICAL(&portal_mux_);
    // Mark the transition before stopping STA, so a queued disconnect event
    // cannot accidentally advance the station failover index.
    portal_active_ = true;
    connected_ = false;
    manual_portal_ = manual;
    manual_portal_duration_ms_ = manual ? duration_ms : 0;
    portal_started_ = now;
    manual_started_ = now;
    last_ap_client_change_ = now;
    ap_sta_count_ = 0;
    ap_client_seen_ = false;
    failed_attempts_ = 0;
    taskEXIT_CRITICAL(&portal_mux_);
    esp_wifi_stop();
    wifi_config_t config;
    memset(&config, 0, sizeof(config));
    copy_string(reinterpret_cast<char *>(config.ap.ssid), sizeof(config.ap.ssid), portal_ssid_);
    copy_string(reinterpret_cast<char *>(config.ap.password), sizeof(config.ap.password),
                HELTEC_PORTAL_PASSWORD);
    config.ap.ssid_len = strlen(portal_ssid_);
    config.ap.channel = 1;
    config.ap.max_connection = 4;
    config.ap.authmode = strlen(HELTEC_PORTAL_PASSWORD) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_mode(WIFI_MODE_AP);
    if (esp_wifi_set_config(WIFI_IF_AP, &config) != ESP_OK || esp_wifi_start() != ESP_OK) {
        taskENTER_CRITICAL(&portal_mux_);
        portal_active_ = false;
        manual_portal_ = false;
        taskEXIT_CRITICAL(&portal_mux_);
        log_line("Could not start fallback AP");
        return;
    }
    current_ssid_[0] = '\0';
    copy_string(current_ip_, sizeof(current_ip_), "192.168.4.1");
    esp_netif_ip_info_t ap_ip_info;
    if (esp_netif_get_ip_info(ap_netif_, &ap_ip_info) == ESP_OK &&
        ap_ip_info.ip.addr != 0)
        esp_ip4addr_ntoa(&ap_ip_info.ip, current_ip_, sizeof(current_ip_));
    publish_status();
    log_line("Fallback portal %s at http://%s/ (%s)", portal_ssid_, current_ip_,
             manual ? "manual" : "automatic");

    start_http_server();
    if (dns_task_ == nullptr)
        xTaskCreate(dns_entry, "davis-dns", 4096, this, 5, &dns_task_);
}

void WifiManager::start_http_server() {
    if (server_ != nullptr) return;
    httpd_config_t httpd_config = HTTPD_DEFAULT_CONFIG();
    httpd_config.server_port = 80;
    httpd_config.max_uri_handlers = 8;
    httpd_config.stack_size = 8192;
    if (httpd_start(&server_, &httpd_config) != ESP_OK) {
        log_line("HTTP server failed to start");
        return;
    }
    httpd_uri_t root = {};
    root.uri = "/";
    root.method = HTTP_GET;
    root.handler = http_root;
    httpd_register_uri_handler(server_, &root);
    httpd_uri_t status = {};
    status.uri = "/status";
    status.method = HTTP_GET;
    status.handler = http_status;
    httpd_register_uri_handler(server_, &status);
    httpd_uri_t config = {};
    config.uri = "/config";
    config.method = HTTP_GET;
    config.handler = http_config;
    httpd_register_uri_handler(server_, &config);
    httpd_uri_t save = {};
    save.uri = "/save";
    save.method = HTTP_GET;
    save.handler = http_save;
    httpd_register_uri_handler(server_, &save);
}

void WifiManager::stop_portal() {
    taskENTER_CRITICAL(&portal_mux_);
    if (!portal_active_) {
        taskEXIT_CRITICAL(&portal_mux_);
        return;
    }
    portal_active_ = false;
    manual_portal_ = false;
    ap_sta_count_ = 0;
    ap_client_seen_ = false;
    taskEXIT_CRITICAL(&portal_mux_);

    connected_ = false;
    esp_wifi_stop();
    current_ssid_[0] = '\0';
    current_ip_[0] = '\0';
    publish_status();
    log_line("Portal stopped; resuming station operation");
}

void WifiManager::publish_status() {
    WifiStatus status;
    memset(&status, 0, sizeof(status));
    taskENTER_CRITICAL(&status_mux_);
    status.connected = connected_;
    status.portal_active = portal_active_;
    copy_string(status.ssid, sizeof(status.ssid), current_ssid_);
    copy_string(status.ip, sizeof(status.ip), current_ip_);
    copy_string(status.portal_ssid, sizeof(status.portal_ssid), portal_ssid_);
    status.expected_txid = expected_txid_;
    taskEXIT_CRITICAL(&status_mux_);
    state_wifi(status);
}

void WifiManager::status(WifiStatus *destination) {
    taskENTER_CRITICAL(&status_mux_);
    destination->connected = connected_;
    destination->portal_active = portal_active_;
    copy_string(destination->ssid, sizeof(destination->ssid), current_ssid_);
    copy_string(destination->ip, sizeof(destination->ip), current_ip_);
    copy_string(destination->portal_ssid, sizeof(destination->portal_ssid), portal_ssid_);
    destination->expected_txid = expected_txid_;
    taskEXIT_CRITICAL(&status_mux_);
}

void WifiManager::event_handler(void *, esp_event_base_t base, int32_t id, void *data) {
    if (manager_instance == nullptr) return;
    if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        taskENTER_CRITICAL(&manager_instance->portal_mux_);
        if (manager_instance->portal_active_) {
            manager_instance->ap_sta_count_++;
            manager_instance->ap_client_seen_ = true;
            manager_instance->last_ap_client_change_ = xTaskGetTickCount();
        }
        taskEXIT_CRITICAL(&manager_instance->portal_mux_);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        taskENTER_CRITICAL(&manager_instance->portal_mux_);
        if (manager_instance->portal_active_) {
            if (manager_instance->ap_sta_count_ > 0) manager_instance->ap_sta_count_--;
            manager_instance->last_ap_client_change_ = xTaskGetTickCount();
        }
        taskEXIT_CRITICAL(&manager_instance->portal_mux_);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const bool was_connected = manager_instance->connected_;
        manager_instance->connected_ = false;
        if (was_connected && !manager_instance->portal_active_ &&
            manager_instance->credential_count_ > 0) {
            manager_instance->current_credential_ =
                (manager_instance->current_credential_ + 1) % manager_instance->credential_count_;
            manager_instance->failed_attempts_ = 0;
        }
        manager_instance->current_ip_[0] = '\0';
        if (manager_instance->events_ != nullptr)
            xEventGroupSetBits(manager_instance->events_, manager_instance->failed_bit);
        manager_instance->publish_status();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        // A queued station event must not resurrect STA status while a manual
        // or fallback AP is active.
        if (manager_instance->portal_active_) return;
        const ip_event_got_ip_t *event = static_cast<const ip_event_got_ip_t *>(data);
        manager_instance->connected_ = true;
        esp_ip4addr_ntoa(&event->ip_info.ip, manager_instance->current_ip_,
                         sizeof(manager_instance->current_ip_));
        if (manager_instance->events_ != nullptr)
            xEventGroupSetBits(manager_instance->events_, manager_instance->connected_bit);
        manager_instance->start_http_server();
        manager_instance->publish_status();
    }
}

namespace {
void append_html(char *buffer, size_t capacity, const char *format, ...) {
    if (buffer == nullptr || capacity == 0) return;
    const size_t used = strlen(buffer);
    if (used >= capacity - 1) return;
    va_list args;
    va_start(args, format);
    const int result = vsnprintf(buffer + used, capacity - used, format, args);
    va_end(args);
    if (result < 0 || static_cast<size_t>(result) >= capacity - used)
        buffer[capacity - 1] = '\0';
}

void html_escape(char *destination, size_t capacity, const char *source) {
    if (capacity == 0) return;
    size_t out = 0;
    if (source != nullptr) {
        for (size_t i = 0; source[i] != '\0' && out + 1 < capacity; ++i) {
            const char *replacement = nullptr;
            switch (source[i]) {
                case '&': replacement = "&amp;"; break;
                case '<': replacement = "&lt;"; break;
                case '>': replacement = "&gt;"; break;
                case '\"': replacement = "&quot;"; break;
                case '\'': replacement = "&#39;"; break;
                default: break;
            }
            if (replacement != nullptr) {
                const size_t length = strlen(replacement);
                if (out + length >= capacity) break;
                memcpy(destination + out, replacement, length);
                out += length;
            } else {
                destination[out++] = source[i];
            }
        }
    }
    destination[out] = '\0';
}

int hex_value(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

bool url_decode(const char *source, char *destination, size_t capacity) {
    if (capacity == 0) return false;
    size_t out = 0;
    for (size_t i = 0; source[i] != '\0'; ++i) {
        char value = source[i];
        if (value == '+') value = ' ';
        else if (value == '%') {
            const int high = hex_value(source[i + 1]);
            const int low = hex_value(source[i + 2]);
            if (source[i + 1] == '\0' || source[i + 2] == '\0' || high < 0 || low < 0) return false;
            value = static_cast<char>((high << 4) | low);
            i += 2;
        }
        if (out + 1 >= capacity) return false;
        destination[out++] = value;
    }
    destination[out] = '\0';
    return true;
}

bool query_get(const char *query, const char *key, char *destination, size_t capacity) {
    char encoded[1024];
    if (httpd_query_key_value(query, key, encoded, sizeof(encoded)) != ESP_OK) return false;
    return url_decode(encoded, destination, capacity);
}

bool query_has(const char *query, const char *key) {
    char value[256];
    return httpd_query_key_value(query, key, value, sizeof(value)) == ESP_OK;
}

bool parse_u16(const char *text, uint16_t &value) {
    if (text == nullptr || text[0] == '\0') return false;
    char *end = nullptr;
    const unsigned long parsed = strtoul(text, &end, 10);
    if (end == text || *end != '\0' || parsed == 0 || parsed > 65535) return false;
    value = static_cast<uint16_t>(parsed);
    return true;
}
}

esp_err_t WifiManager::http_root(httpd_req_t *request) {
    ReadingData readings;
    WifiStatus wifi;
    state_readings(&readings);
    wifi_manager.status(&wifi);
    char *html = static_cast<char *>(malloc(8192));
    if (html == nullptr) return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
    html[0] = '\0';
    append_html(html, 8192,
        "<!doctype html><html><head><meta name='viewport' content='width=device-width'>"
        "<title>Davis receiver</title></head><body><h1>Davis receiver</h1>"
        "<p><a href='/config'>Configure settings</a> | <a href='/status'>Status</a></p><h2>Current readings</h2><ul>");
    if (readings.weather_valid) {
        append_html(html, 8192,
            "<li>Wind: %.2f m/s, direction %.1f degrees</li><li>Rain rate: %.2f mm/hour</li>"
            "<li>UV: %.2f, solar: %.1f W/m2</li>",
            readings.wind_speed_mps, readings.wind_direction, readings.rain_rate,
            readings.uv, readings.solar);
    } else append_html(html, 8192, "<li>Waiting for Davis weather data</li>");
    if (readings.davis_environment_valid) {
        append_html(html, 8192, "<li>Davis temperature: %.2f C, humidity: %.1f %%</li>",
                    readings.davis_temperature_c, readings.davis_humidity);
    }
    if (readings.environment_valid) {
        append_html(html, 8192,
                    "<li>BME280: %.2f C, %.1f %% RH, %.2f hPa</li>",
                    readings.temperature_c, readings.humidity, readings.pressure_hpa);
    }
    char escaped_packet[256], escaped_ssid[132], escaped_ip[64];
    html_escape(escaped_packet, sizeof(escaped_packet), readings.last_packet);
    html_escape(escaped_ssid, sizeof(escaped_ssid), wifi.ssid);
    html_escape(escaped_ip, sizeof(escaped_ip), wifi.ip);
    append_html(html, 8192,
                "<li>RSSI: %d dBm, packets: %lu, lost: %lu</li><li>Last packet: %s</li></ul>"
                "<h2>Network</h2><p>%s %s at %s</p></body></html>",
                readings.rssi, static_cast<unsigned long>(readings.packets),
                static_cast<unsigned long>(readings.lost), escaped_packet,
                wifi.connected ? "Connected to" : (wifi.portal_active ? "Portal active; station:" : "Station:"),
                escaped_ssid, escaped_ip);
    httpd_resp_set_type(request, "text/html");
    httpd_resp_sendstr(request, html);
    free(html);
    return ESP_OK;
}

esp_err_t WifiManager::http_status(httpd_req_t *request) {
    return http_root(request);
}

esp_err_t WifiManager::http_config(httpd_req_t *request) {
    const HeltecSettings &settings = heltec_settings();
    char *html = static_cast<char *>(malloc(8192));
    if (html == nullptr) return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
    html[0] = '\0';
    append_html(html, 8192,
        "<!doctype html><html><head><meta name='viewport' content='width=device-width'>"
        "<title>Davis configuration</title></head><body><h1>Davis configuration</h1>"
        "<p><a href='/'>Current readings</a></p>"
        "<p>Settings schema version %u. Increment HELTEC_SETTINGS_VERSION in config.h "
        "to replace saved settings with compile-time defaults.</p>"
        "<form action='/save' method='get'>",
        static_cast<unsigned>(HELTEC_SETTINGS_VERSION));
    for (size_t i = 0; i < 3; ++i) {
        char ssid[132], psk[260];
        html_escape(ssid, sizeof(ssid), settings.ssid[i]);
        html_escape(psk, sizeof(psk), settings.psk[i]);
        append_html(html, 8192,
                    "<label>SSID %zu <input name='ssid%zu' maxlength='32' value='%s'></label><br>"
                    "<label>PSK %zu <input name='psk%zu' type='password' maxlength='64' value='%s'></label><br>",
                    i + 1, i, ssid, i + 1, i, psk);
    }
    char escaped[512];
    html_escape(escaped, sizeof(escaped), settings.weewx_ip);
    append_html(html, 8192,
                "<h2>WeeWX UDP</h2><label>IPv4 <input name='weewx' maxlength='15' value='%s' required></label><br>"
                "<label>Port <input name='udpport' type='number' min='1' max='65535' value='%u' required></label><br>"
                "<label>Davis TXID <input name='txid' type='number' min='0' max='7' value='%d' required></label><br>",
                escaped, settings.weewx_port, settings.expected_txid);
    char mqtt_host[256], mqtt_cid[256], mqtt_user[256], mqtt_pass[256], mqtt_topic[384];
    html_escape(mqtt_host, sizeof(mqtt_host), settings.mqtt_host);
    html_escape(mqtt_cid, sizeof(mqtt_cid), settings.mqtt_client_id);
    html_escape(mqtt_user, sizeof(mqtt_user), settings.mqtt_username);
    html_escape(mqtt_pass, sizeof(mqtt_pass), settings.mqtt_password);
    html_escape(mqtt_topic, sizeof(mqtt_topic), settings.mqtt_base_topic);
    append_html(html, 8192,
                "<h2>MQTT</h2><input type='hidden' name='mq_present' value='1'>"
                "<label>Enabled <input name='mqena' type='checkbox' value='1'%s></label><br>"
                "<label>Broker <input name='mqhost' maxlength='63' value='%s'></label><br>"
                "<label>Port <input name='mqport' type='number' min='1' max='65535' value='%u'></label><br>"
                "<label>Client ID <input name='mqcid' maxlength='63' value='%s'></label><br>"
                "<label>Username <input name='mquser' maxlength='63' value='%s'></label><br>"
                "<label>Password <input name='mqpass' type='password' maxlength='63' value='%s'></label><br>"
                "<label>Base topic <input name='mqtopic' maxlength='95' value='%s'></label><br>"
                "<label>Keepalive <input name='mqkeep' type='number' min='1' value='%u'></label><br>"
                "<label>Retry ms <input name='mqretry' type='number' min='1' value='%lu'></label><br>",
                settings.mqtt_enabled ? " checked" : "", mqtt_host, settings.mqtt_port,
                mqtt_cid, mqtt_user, mqtt_pass, mqtt_topic, settings.mqtt_keepalive,
                static_cast<unsigned long>(settings.mqtt_retry_ms));
    append_html(html, 8192,
                "<h2>Sensors</h2><input type='hidden' name='bme_present' value='1'>"
                "<label>BME280 enabled <input name='bme' type='checkbox' value='1'%s></label><br>"
                "<button type='submit'>Save and reboot</button></form></body></html>",
                settings.bme_enabled ? " checked" : "");
    httpd_resp_set_type(request, "text/html");
    httpd_resp_sendstr(request, html);
    free(html);
    return ESP_OK;
}

esp_err_t WifiManager::http_save(httpd_req_t *request) {
    char query[4096] = {};
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK)
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "query too long");
    HeltecSettings updated = heltec_settings();
    char value[65] = {}, address[16] = {}, txid[8] = {};

    // Accept both the original single-SSID portal form and the full form.
    const char *ssid_key = query_has(query, "ssid0") ? "ssid0" : "ssid";
    const char *psk_key = query_has(query, "psk0") ? "psk0" : "psk";
    if (!query_get(query, ssid_key, updated.ssid[0], sizeof(updated.ssid[0])) ||
        !query_get(query, "weewx", address, sizeof(address)) ||
        !query_get(query, "txid", txid, sizeof(txid)))
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "missing field");
    copy_string(updated.weewx_ip, sizeof(updated.weewx_ip), address);
    updated.expected_txid = atoi(txid);
    if (!query_get(query, psk_key, updated.psk[0], sizeof(updated.psk[0])))
        updated.psk[0][0] = '\0';
    for (size_t i = 1; i < 3; ++i) {
        char key[8];
        snprintf(key, sizeof(key), "ssid%zu", i);
        if (query_get(query, key, updated.ssid[i], sizeof(updated.ssid[i]))) {
            snprintf(key, sizeof(key), "psk%zu", i);
            if (!query_get(query, key, updated.psk[i], sizeof(updated.psk[i])))
                updated.psk[i][0] = '\0';
        }
    }
    if (query_get(query, "udpport", value, sizeof(value))) {
        uint16_t port = 0;
        if (!parse_u16(value, port)) return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid UDP port");
        updated.weewx_port = port;
    }

    if (query_has(query, "mq_present") || query_has(query, "mqhost")) {
        updated.mqtt_enabled = query_has(query, "mqena");
        if (!query_get(query, "mqhost", updated.mqtt_host, sizeof(updated.mqtt_host)) ||
            !query_get(query, "mqport", value, sizeof(value)) ||
            !query_get(query, "mqcid", updated.mqtt_client_id, sizeof(updated.mqtt_client_id)) ||
            !query_get(query, "mqtopic", updated.mqtt_base_topic, sizeof(updated.mqtt_base_topic)))
            return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "missing MQTT field");
        uint16_t port = 0;
        if (!parse_u16(value, port)) return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid MQTT port");
        updated.mqtt_port = port;
        query_get(query, "mquser", updated.mqtt_username, sizeof(updated.mqtt_username));
        query_get(query, "mqpass", updated.mqtt_password, sizeof(updated.mqtt_password));
        if (query_get(query, "mqkeep", value, sizeof(value))) {
            uint16_t keepalive = 0;
            if (!parse_u16(value, keepalive)) return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid keepalive");
            updated.mqtt_keepalive = keepalive;
        }
        if (query_get(query, "mqretry", value, sizeof(value))) {
            char *end = nullptr;
            const unsigned long retry = strtoul(value, &end, 10);
            if (end == value || *end != '\0' || retry == 0) return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid retry");
            updated.mqtt_retry_ms = static_cast<uint32_t>(retry);
        }
    }
    if (query_has(query, "bme_present") || query_has(query, "bme"))
        updated.bme_enabled = query_has(query, "bme");

    if (!heltec_settings_save(updated))
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid setting");
    httpd_resp_set_type(request, "text/html");
    httpd_resp_sendstr(request, "Settings saved. The receiver is rebooting.");
    vTaskDelay(pdMS_TO_TICKS(750));
    esp_restart();
    return ESP_OK;
}

void WifiManager::dns_entry(void *argument) {
    static_cast<WifiManager *>(argument)->dns_loop();
    vTaskDelete(nullptr);
}

void WifiManager::dns_loop() {
    for (;;) {
        if (!portal_active_) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd < 0) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        struct timeval timeout = {1, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        sockaddr_in address;
        memset(&address, 0, sizeof(address));
        address.sin_family = AF_INET;
        address.sin_port = htons(53);
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
            ::close(fd);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        while (portal_active_) {
            uint8_t query[512];
            sockaddr_in source;
            socklen_t source_length = sizeof(source);
            const int length = recvfrom(fd, query, sizeof(query), 0,
                                        reinterpret_cast<sockaddr *>(&source), &source_length);
            if (length < 12) continue;
            size_t end = 12;
            while (end < static_cast<size_t>(length) && query[end] != 0) {
                const uint8_t label_length = query[end];
                end += 1 + label_length;
                if (end > static_cast<size_t>(length)) break;
            }
            end += 5; // root label and QTYPE/QCLASS
            if (end > static_cast<size_t>(length) || end + 16 > sizeof(query)) continue;
            uint8_t response[512];
            memcpy(response, query, end);
            response[2] = 0x81;
            response[3] = 0x80;
            response[4] = response[5] = 0;
            response[6] = 0;
            response[7] = 1;
            response[8] = response[9] = response[10] = response[11] = 0;
            response[end] = 0xC0; response[end + 1] = 0x0C;
            response[end + 2] = 0; response[end + 3] = 1; // A
            response[end + 4] = 0; response[end + 5] = 1; // IN
            response[end + 6] = response[end + 7] = response[end + 8] = 0;
            response[end + 9] = 60;
            response[end + 10] = 0; response[end + 11] = 4;
            sockaddr_in ap_address;
            inet_aton(current_ip_, &ap_address.sin_addr);
            memcpy(response + end + 12, &ap_address.sin_addr.s_addr, 4);
            sendto(fd, response, end + 16, 0, reinterpret_cast<sockaddr *>(&source), source_length);
        }
        ::close(fd);
    }
}

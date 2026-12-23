#include "pico2w/web_server.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/cyw43_arch.h"
#include "lwip/pbuf.h"
#include "pico2w/config.h"
#include "pico2w/settings.h"

namespace {
DavisWebState web_state;

void append_text(char *buffer, size_t capacity, const char *format, ...) {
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
            } else destination[out++] = source[i];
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

bool url_decode(const char *source, size_t length, char *destination, size_t capacity) {
    if (capacity == 0) return false;
    size_t out = 0;
    for (size_t i = 0; i < length; ++i) {
        char value = source[i];
        if (value == '+') value = ' ';
        else if (value == '%') {
            if (i + 2 >= length) return false;
            const int high = hex_value(source[i + 1]);
            const int low = hex_value(source[i + 2]);
            if (high < 0 || low < 0) return false;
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
    if (query == nullptr || key == nullptr) return false;
    const size_t key_length = strlen(key);
    const char *cursor = query;
    while (*cursor != '\0') {
        const char *end = strchr(cursor, '&');
        if (end == nullptr) end = cursor + strlen(cursor);
        const char *equals = static_cast<const char *>(memchr(cursor, '=', end - cursor));
        if (equals != nullptr && static_cast<size_t>(equals - cursor) == key_length &&
            strncmp(cursor, key, key_length) == 0)
            return url_decode(equals + 1, end - equals - 1, destination, capacity);
        cursor = *end == '&' ? end + 1 : end;
    }
    return false;
}

bool query_has(const char *query, const char *key) {
    char value[256];
    return query_get(query, key, value, sizeof(value));
}

bool parse_u16(const char *text, uint16_t &value) {
    if (text == nullptr || text[0] == '\0') return false;
    char *end = nullptr;
    const unsigned long parsed = strtoul(text, &end, 10);
    if (end == text || *end != '\0' || parsed == 0 || parsed > 65535) return false;
    value = static_cast<uint16_t>(parsed);
    return true;
}

void render_dashboard(char *output, size_t capacity) {
    DavisWebState state;
    davis_web_state_snapshot(&state);
    output[0] = '\0';
    append_text(output, capacity,
        "<!doctype html><html><head><meta name='viewport' content='width=device-width'>"
        "<title>Davis receiver</title></head><body><h1>Davis receiver</h1>"
        "<p><a href='/config'>Configure settings</a></p><h2>Current readings</h2><ul>");
    if (state.weather.wind_valid) {
        append_text(output, capacity,
                    "<li>Wind: %.2f m/s, direction %.1f degrees</li>",
                    state.weather.wind_speed, state.weather.wind_direction);
    } else append_text(output, capacity, "<li>Waiting for Davis weather data</li>");
    if (state.weather.rain_valid)
        append_text(output, capacity, "<li>Rain rate: %.2f mm/hour</li>", state.weather.rain_rate);
    if (state.weather.temperature_valid)
        append_text(output, capacity, "<li>Outside temperature: %.2f C</li>", state.weather.temperature);
    if (state.weather.humidity_valid)
        append_text(output, capacity, "<li>Outside humidity: %.1f %%</li>", state.weather.humidity);
    if (state.weather.uv_valid)
        append_text(output, capacity, "<li>UV: %.2f</li>", state.weather.uv);
    if (state.weather.radiation_valid)
        append_text(output, capacity, "<li>Solar radiation: %.1f W/m2</li>", state.weather.radiation);
    if (state.environment_valid) {
        append_text(output, capacity, "<li>BME280: %.2f C, %.1f %% RH, %.2f hPa</li>",
                    state.temperature_c, state.humidity, state.pressure_hpa);
    }
    char description[128], udp_address[64], mqtt_host[256];
    html_escape(description, sizeof(description), state.last_packet);
    html_escape(udp_address, sizeof(udp_address), davis_settings().weewx_address);
    html_escape(mqtt_host, sizeof(mqtt_host),
                davis_settings().mqtt_enabled ? davis_settings().mqtt_host : "disabled");
    append_text(output, capacity,
                "<li>RSSI: %d dBm, packets: %lu, lost: %lu</li><li>Last packet: %s</li></ul>"
                "<h2>Destinations</h2><p>WeeWX UDP: %s:%u</p><p>MQTT: %s</p></body></html>",
                state.rssi, static_cast<unsigned long>(state.packets),
                static_cast<unsigned long>(state.lost), description,
                udp_address, davis_settings().weewx_port, mqtt_host);
}

void render_config(char *output, size_t capacity) {
    const DavisSettings &settings = davis_settings();
    output[0] = '\0';
    append_text(output, capacity,
        "<!doctype html><html><head><meta name='viewport' content='width=device-width'>"
        "<title>Davis configuration</title></head><body><h1>Davis configuration</h1>"
        "<p><a href='/'>Current readings</a></p>"
        "<p>Settings schema version %u. Increment DAVIS_SETTINGS_VERSION in config.h "
        "to replace saved settings with compile-time defaults.</p>"
        "<form action='/save' method='get'><input type='hidden' name='open_present' value='1'>",
        static_cast<unsigned>(DAVIS_SETTINGS_VERSION));
    for (size_t i = 0; i < 3; ++i) {
        char ssid[132], psk[260];
        html_escape(ssid, sizeof(ssid), settings.ssid[i]);
        html_escape(psk, sizeof(psk), settings.psk[i]);
        append_text(output, capacity,
                    "<label>SSID %zu <input name='ssid%zu' maxlength='32' value='%s'></label><br>"
                    "<label>PSK %zu <input name='psk%zu' type='password' maxlength='64' value='%s'></label><br>"
                    "<label>Open network <input name='open%zu' type='checkbox' value='1'%s></label><br>",
                    i + 1, i, ssid, i + 1, i, psk, i,
                    (settings.open[i] || settings.psk[i][0] == '\0') ? " checked" : "");
    }
    char address[64];
    html_escape(address, sizeof(address), settings.weewx_address);
    append_text(output, capacity,
                "<h2>WeeWX UDP</h2><label>IPv4 <input name='weewx' maxlength='15' value='%s' required></label><br>"
                "<label>Port <input name='udpport' type='number' min='1' max='65535' value='%u' required></label><br>",
                address, settings.weewx_port);
    char host[256], client[256], username[256], password[256], topic[384];
    html_escape(host, sizeof(host), settings.mqtt_host);
    html_escape(client, sizeof(client), settings.mqtt_client_id);
    html_escape(username, sizeof(username), settings.mqtt_username);
    html_escape(password, sizeof(password), settings.mqtt_password);
    html_escape(topic, sizeof(topic), settings.mqtt_base_topic);
    append_text(output, capacity,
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
                settings.mqtt_enabled ? " checked" : "", host, settings.mqtt_port,
                client, username, password, topic, settings.mqtt_keepalive,
                static_cast<unsigned long>(settings.mqtt_retry_ms));
    append_text(output, capacity,
                "<h2>Sensors</h2><input type='hidden' name='bme_present' value='1'>"
                "<label>BME280 enabled <input name='bme' type='checkbox' value='1'%s></label><br>"
                "<button type='submit'>Save and reboot</button></form></body></html>",
                settings.bme_enabled ? " checked" : "");
}
}

void davis_web_state_davis(const davis_mqtt_observation::Observation &weather,
                           int rssi, uint32_t packets, uint32_t lost,
                           const char *description) {
    web_state.weather = weather;
    web_state.rssi = rssi;
    web_state.packets = packets;
    web_state.lost = lost;
    snprintf(web_state.last_packet, sizeof(web_state.last_packet), "%s",
             description == nullptr ? "" : description);
}

void davis_web_state_environment(float temperature_c, float humidity, float pressure_hpa) {
    web_state.temperature_c = temperature_c;
    web_state.humidity = humidity;
    web_state.pressure_hpa = pressure_hpa;
    web_state.environment_valid = true;
}

void davis_web_state_snapshot(DavisWebState *destination) {
    if (destination != nullptr) *destination = web_state;
}

DavisWebServer *DavisWebServer::instance_ = nullptr;

DavisWebServer::DavisWebServer() {
    instance_ = this;
}

DavisWebServer &davis_web_server() {
    static DavisWebServer server;
    return server;
}

bool DavisWebServer::start() {
    if (listener_ != nullptr) return true;
    cyw43_arch_lwip_begin();
    listener_ = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (listener_ == nullptr || tcp_bind(listener_, IP_ADDR_ANY, 80) != ERR_OK) {
        if (listener_ != nullptr) tcp_close(listener_);
        listener_ = nullptr;
        cyw43_arch_lwip_end();
        return false;
    }
    tcp_pcb *listening = tcp_listen(listener_);
    if (listening == nullptr) {
        tcp_close(listener_);
        listener_ = nullptr;
        cyw43_arch_lwip_end();
        return false;
    }
    listener_ = listening;
    tcp_arg(listener_, this);
    tcp_accept(listener_, accept_callback);
    cyw43_arch_lwip_end();
    return true;
}

err_t DavisWebServer::accept_callback(void *argument, tcp_pcb *new_connection, err_t error) {
    DavisWebServer *self = static_cast<DavisWebServer *>(argument);
    if (error != ERR_OK || new_connection == nullptr) return error;
    if (self->connection_ != nullptr) {
        tcp_abort(new_connection);
        return ERR_OK;
    }
    self->connection_ = new_connection;
    self->request_used_ = 0;
    self->request_[0] = '\0';
    self->responding_ = false;
    self->poll_count_ = 0;
    tcp_arg(new_connection, self);
    tcp_recv(new_connection, receive_callback);
    tcp_sent(new_connection, sent_callback);
    tcp_poll(new_connection, poll_callback, 10);
    tcp_err(new_connection, error_callback);
    return ERR_OK;
}

err_t DavisWebServer::receive_callback(void *argument, tcp_pcb *pcb, pbuf *packet, err_t error) {
    DavisWebServer *self = static_cast<DavisWebServer *>(argument);
    if (error != ERR_OK || packet == nullptr) {
        if (packet != nullptr) pbuf_free(packet);
        self->close_connection();
        return ERR_OK;
    }
    if (!self->responding_) {
        self->poll_count_ = 0;
        const size_t available = sizeof(self->request_) - 1 - self->request_used_;
        const size_t amount = packet->tot_len < available ? packet->tot_len : available;
        if (amount != 0) pbuf_copy_partial(packet, self->request_ + self->request_used_, amount, 0);
        self->request_used_ += amount;
        self->request_[self->request_used_] = '\0';
    }
    tcp_recved(pcb, packet->tot_len);
    pbuf_free(packet);
    if (!self->responding_ && strstr(self->request_, "\r\n\r\n") != nullptr) self->handle_request();
    else if (!self->responding_ && self->request_used_ == sizeof(self->request_) - 1) {
        snprintf(self->response_, sizeof(self->response_), "Request too large");
        self->send_response("400 Bad Request", self->response_);
    }
    return ERR_OK;
}

err_t DavisWebServer::poll_callback(void *argument, tcp_pcb *) {
    DavisWebServer *self = static_cast<DavisWebServer *>(argument);
    if (!self->responding_ && ++self->poll_count_ >= 20) self->close_connection();
    return ERR_OK;
}

err_t DavisWebServer::sent_callback(void *argument, tcp_pcb *, uint16_t) {
    DavisWebServer *self = static_cast<DavisWebServer *>(argument);
    self->close_connection();
    return ERR_OK;
}

void DavisWebServer::error_callback(void *argument, err_t) {
    DavisWebServer *self = static_cast<DavisWebServer *>(argument);
    // lwIP has already released the failed PCB at this point.
    self->connection_ = nullptr;
    self->request_used_ = 0;
    self->responding_ = false;
}

void DavisWebServer::close_connection() {
    if (connection_ != nullptr) {
        tcp_arg(connection_, nullptr);
        tcp_recv(connection_, nullptr);
        tcp_sent(connection_, nullptr);
        tcp_err(connection_, nullptr);
        tcp_close(connection_);
        connection_ = nullptr;
    }
    request_used_ = 0;
    responding_ = false;
}

void DavisWebServer::send_response(const char *status, const char *body) {
    if (connection_ == nullptr) return;
    const char *content = body == nullptr ? "" : body;
    size_t body_length = strlen(content);
    char header[160];
    int header_length = snprintf(header, sizeof(header),
        "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: %u\r\n\r\n",
        status, static_cast<unsigned>(body_length));
    if (header_length < 0) return;
    if (static_cast<size_t>(header_length) + body_length >= sizeof(wire_)) {
        body_length = sizeof(wire_) - header_length - 1;
        header_length = snprintf(header, sizeof(header),
            "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: %u\r\n\r\n",
            status, static_cast<unsigned>(body_length));
    }
    memcpy(wire_, header, header_length);
    memcpy(wire_ + header_length, content, body_length);
    const size_t total = header_length + body_length;
    responding_ = true;
    if (tcp_write(connection_, wire_, total, TCP_WRITE_FLAG_COPY) != ERR_OK ||
        tcp_output(connection_) != ERR_OK) close_connection();
}

void DavisWebServer::handle_request() {
    char *line_end = strstr(request_, "\r\n");
    if (line_end == nullptr) {
        snprintf(response_, sizeof(response_), "Bad request");
        send_response("400 Bad Request", response_);
        return;
    }
    *line_end = '\0';
    if (strncmp(request_, "GET ", 4) != 0) {
        snprintf(response_, sizeof(response_), "Bad request");
        send_response("400 Bad Request", response_);
        return;
    }
    char *uri = request_ + 4;
    char *uri_end = strchr(uri, ' ');
    if (uri_end == nullptr) {
        snprintf(response_, sizeof(response_), "Bad request");
        send_response("400 Bad Request", response_);
        return;
    }
    *uri_end = '\0';
    if (strncmp(uri, "http://", 7) == 0) {
        char *path = strchr(uri + 7, '/');
        if (path == nullptr) strcpy(uri, "/");
        else memmove(uri, path, strlen(path) + 1);
    }
    char *query = strchr(uri, '?');
    if (query != nullptr) {
        *query = '\0';
        ++query;
    }
    if (strcmp(uri, "/save") == 0) {
        handle_save(query == nullptr ? "" : query);
        return;
    }
    if (strcmp(uri, "/config") == 0) render_config(response_, sizeof(response_));
    else render_dashboard(response_, sizeof(response_));
    send_response("200 OK", response_);
}

void DavisWebServer::handle_save(const char *query) {
    DavisSettings updated = davis_settings();
    char value[256] = {};
    if (!query_get(query, "ssid0", updated.ssid[0], sizeof(updated.ssid[0])) &&
        !query_get(query, "ssid", updated.ssid[0], sizeof(updated.ssid[0]))) {
        snprintf(response_, sizeof(response_), "Missing SSID");
        send_response("400 Bad Request", response_);
        return;
    }
    if (!query_get(query, "psk0", updated.psk[0], sizeof(updated.psk[0])) &&
        !query_get(query, "psk", updated.psk[0], sizeof(updated.psk[0]))) updated.psk[0][0] = '\0';
    const bool open_form = query_has(query, "open_present");
    if (open_form) updated.open[0] = query_has(query, "open0");
    if (updated.psk[0][0] == '\0') updated.open[0] = true;
    for (size_t i = 1; i < 3; ++i) {
        char key[8];
        snprintf(key, sizeof(key), "ssid%zu", i);
        if (query_get(query, key, updated.ssid[i], sizeof(updated.ssid[i]))) {
            snprintf(key, sizeof(key), "psk%zu", i);
            if (!query_get(query, key, updated.psk[i], sizeof(updated.psk[i]))) updated.psk[i][0] = '\0';
        }
        if (open_form) {
            snprintf(key, sizeof(key), "open%zu", i);
            updated.open[i] = query_has(query, key);
        }
        if (updated.psk[i][0] == '\0') updated.open[i] = true;
    }
    if (!query_get(query, "weewx", updated.weewx_address, sizeof(updated.weewx_address))) {
        snprintf(response_, sizeof(response_), "Missing WeeWX address");
        send_response("400 Bad Request", response_);
        return;
    }
    if (query_get(query, "udpport", value, sizeof(value))) {
        uint16_t port = 0;
        if (!parse_u16(value, port)) {
            snprintf(response_, sizeof(response_), "Invalid UDP port");
            send_response("400 Bad Request", response_);
            return;
        }
        updated.weewx_port = port;
    }
    if (query_has(query, "mq_present") || query_has(query, "mqhost")) {
        updated.mqtt_enabled = query_has(query, "mqena");
        if (!query_get(query, "mqhost", updated.mqtt_host, sizeof(updated.mqtt_host)) ||
            !query_get(query, "mqport", value, sizeof(value)) ||
            !query_get(query, "mqcid", updated.mqtt_client_id, sizeof(updated.mqtt_client_id)) ||
            !query_get(query, "mqtopic", updated.mqtt_base_topic, sizeof(updated.mqtt_base_topic))) {
            snprintf(response_, sizeof(response_), "Missing MQTT field");
            send_response("400 Bad Request", response_);
            return;
        }
        uint16_t port = 0;
        if (!parse_u16(value, port)) {
            snprintf(response_, sizeof(response_), "Invalid MQTT port");
            send_response("400 Bad Request", response_);
            return;
        }
        updated.mqtt_port = port;
        query_get(query, "mquser", updated.mqtt_username, sizeof(updated.mqtt_username));
        query_get(query, "mqpass", updated.mqtt_password, sizeof(updated.mqtt_password));
        if (query_get(query, "mqkeep", value, sizeof(value))) {
            uint16_t keepalive = 0;
            if (!parse_u16(value, keepalive)) {
                snprintf(response_, sizeof(response_), "Invalid keepalive");
                send_response("400 Bad Request", response_);
                return;
            }
            updated.mqtt_keepalive = keepalive;
        }
        if (query_get(query, "mqretry", value, sizeof(value))) {
            char *end = nullptr;
            const unsigned long retry = strtoul(value, &end, 10);
            if (end == value || *end != '\0' || retry == 0) {
                snprintf(response_, sizeof(response_), "Invalid retry");
                send_response("400 Bad Request", response_);
                return;
            }
            updated.mqtt_retry_ms = static_cast<uint32_t>(retry);
        }
    }
    if (query_has(query, "bme_present") || query_has(query, "bme"))
        updated.bme_enabled = query_has(query, "bme");
    if (!davis_settings_save(updated)) {
        snprintf(response_, sizeof(response_), "Invalid setting");
        send_response("400 Bad Request", response_);
        return;
    }
    reboot_requested_ = true;
    snprintf(response_, sizeof(response_),
             "Settings saved. The receiver is rebooting. <a href='/'>Return</a>");
    send_response("200 OK", response_);
}

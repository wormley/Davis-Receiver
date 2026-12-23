#include "settings.h"

#include <stdio.h>
#include <string.h>
#include "config.h"
#include "lwip/inet.h"
#include "nvs.h"

namespace {
HeltecSettings current_settings;
bool settings_loaded = false;

void copy_string(char *destination, size_t capacity, const char *source) {
    if (capacity == 0) return;
    snprintf(destination, capacity, "%s", source == nullptr ? "" : source);
}

HeltecSettings defaults() {
    HeltecSettings settings = {};
    const char *ssids[] = {HELTEC_WIFI_SSID_1, HELTEC_WIFI_SSID_2, HELTEC_WIFI_SSID_3};
    const char *psks[] = {HELTEC_WIFI_PSK_1, HELTEC_WIFI_PSK_2, HELTEC_WIFI_PSK_3};
    for (size_t i = 0; i < 3; ++i) {
        copy_string(settings.ssid[i], sizeof(settings.ssid[i]), ssids[i]);
        copy_string(settings.psk[i], sizeof(settings.psk[i]), psks[i]);
    }
    copy_string(settings.weewx_ip, sizeof(settings.weewx_ip), HELTEC_WEEWX_IP);
    settings.weewx_port = HELTEC_WEEWX_PORT;
    settings.expected_txid = HELTEC_EXPECTED_TXID;
    settings.mqtt_enabled = HELTEC_MQTT_ENABLED;
    copy_string(settings.mqtt_host, sizeof(settings.mqtt_host), HELTEC_MQTT_HOST);
    settings.mqtt_port = HELTEC_MQTT_PORT;
    copy_string(settings.mqtt_client_id, sizeof(settings.mqtt_client_id), HELTEC_MQTT_CLIENT_ID);
    copy_string(settings.mqtt_username, sizeof(settings.mqtt_username), HELTEC_MQTT_USERNAME);
    copy_string(settings.mqtt_password, sizeof(settings.mqtt_password), HELTEC_MQTT_PASSWORD);
    copy_string(settings.mqtt_base_topic, sizeof(settings.mqtt_base_topic), HELTEC_MQTT_BASE_TOPIC);
    settings.mqtt_keepalive = HELTEC_MQTT_KEEPALIVE;
    settings.mqtt_retry_ms = HELTEC_MQTT_RETRY_MS;
    settings.bme_enabled = HELTEC_BME280_ENABLED;
    return settings;
}

bool read_string(nvs_handle_t handle, const char *key, char *destination, size_t capacity) {
    size_t length = capacity;
    if (nvs_get_str(handle, key, destination, &length) != ESP_OK) return false;
    destination[capacity - 1] = '\0';
    return true;
}

void read_settings(nvs_handle_t handle, HeltecSettings &settings) {
    for (size_t i = 0; i < 3; ++i) {
        char key[8];
        snprintf(key, sizeof(key), "ssid%zu", i);
        read_string(handle, key, settings.ssid[i], sizeof(settings.ssid[i]));
        snprintf(key, sizeof(key), "psk%zu", i);
        read_string(handle, key, settings.psk[i], sizeof(settings.psk[i]));
    }
    read_string(handle, "weewx", settings.weewx_ip, sizeof(settings.weewx_ip));
    uint8_t value8 = 0;
    if (nvs_get_u8(handle, "txid", &value8) == ESP_OK && value8 <= 7)
        settings.expected_txid = value8;
    uint16_t value16 = 0;
    if (nvs_get_u16(handle, "udpport", &value16) == ESP_OK && value16 != 0)
        settings.weewx_port = value16;
    if (nvs_get_u8(handle, "mqena", &value8) == ESP_OK) settings.mqtt_enabled = value8 != 0;
    read_string(handle, "mqhost", settings.mqtt_host, sizeof(settings.mqtt_host));
    if (nvs_get_u16(handle, "mqport", &value16) == ESP_OK && value16 != 0)
        settings.mqtt_port = value16;
    read_string(handle, "mqcid", settings.mqtt_client_id, sizeof(settings.mqtt_client_id));
    read_string(handle, "mquser", settings.mqtt_username, sizeof(settings.mqtt_username));
    read_string(handle, "mqpass", settings.mqtt_password, sizeof(settings.mqtt_password));
    read_string(handle, "mqtopic", settings.mqtt_base_topic, sizeof(settings.mqtt_base_topic));
    if (nvs_get_u16(handle, "mqkeep", &value16) == ESP_OK && value16 != 0)
        settings.mqtt_keepalive = value16;
    uint32_t value32 = 0;
    if (nvs_get_u32(handle, "mqretry", &value32) == ESP_OK && value32 != 0)
        settings.mqtt_retry_ms = value32;
    if (nvs_get_u8(handle, "bme", &value8) == ESP_OK) settings.bme_enabled = value8 != 0;
}

bool valid(const HeltecSettings &settings) {
    for (size_t i = 0; i < 3; ++i) {
        if (strlen(settings.ssid[i]) > 32 || strlen(settings.psk[i]) > 64) return false;
    }
    struct in_addr address = {};
    if (settings.weewx_ip[0] == '\0' || inet_aton(settings.weewx_ip, &address) == 0 ||
        settings.weewx_port == 0 || settings.expected_txid < 0 || settings.expected_txid > 7)
        return false;
    if (!settings.mqtt_enabled) return true;
    if (settings.mqtt_host[0] == '\0' || settings.mqtt_client_id[0] == '\0' ||
        settings.mqtt_base_topic[0] == '\0' || settings.mqtt_port == 0 ||
        settings.mqtt_keepalive == 0 || settings.mqtt_retry_ms == 0)
        return false;
    return true;
}
}

const HeltecSettings &heltec_settings() {
    return current_settings;
}

bool heltec_settings_save(const HeltecSettings &settings) {
    if (!valid(settings)) return false;
    nvs_handle_t handle;
    if (nvs_open("davis", NVS_READWRITE, &handle) != ESP_OK) return false;
    nvs_set_u8(handle, "cfg", 1);
    nvs_set_u8(handle, "ver", HELTEC_SETTINGS_VERSION);
    for (size_t i = 0; i < 3; ++i) {
        char key[8];
        snprintf(key, sizeof(key), "ssid%zu", i);
        nvs_set_str(handle, key, settings.ssid[i]);
        snprintf(key, sizeof(key), "psk%zu", i);
        nvs_set_str(handle, key, settings.psk[i]);
    }
    nvs_set_str(handle, "weewx", settings.weewx_ip);
    nvs_set_u16(handle, "udpport", settings.weewx_port);
    nvs_set_u8(handle, "txid", static_cast<uint8_t>(settings.expected_txid));
    nvs_set_u8(handle, "mqena", settings.mqtt_enabled ? 1 : 0);
    nvs_set_str(handle, "mqhost", settings.mqtt_host);
    nvs_set_u16(handle, "mqport", settings.mqtt_port);
    nvs_set_str(handle, "mqcid", settings.mqtt_client_id);
    nvs_set_str(handle, "mquser", settings.mqtt_username);
    nvs_set_str(handle, "mqpass", settings.mqtt_password);
    nvs_set_str(handle, "mqtopic", settings.mqtt_base_topic);
    nvs_set_u16(handle, "mqkeep", settings.mqtt_keepalive);
    nvs_set_u32(handle, "mqretry", settings.mqtt_retry_ms);
    nvs_set_u8(handle, "bme", settings.bme_enabled ? 1 : 0);
    const esp_err_t result = nvs_commit(handle);
    nvs_close(handle);
    if (result == ESP_OK) current_settings = settings;
    return result == ESP_OK;
}

bool heltec_settings_load() {
    if (settings_loaded) return true;
    settings_loaded = true;
    current_settings = defaults();
    nvs_handle_t handle;
    if (nvs_open("davis", NVS_READONLY, &handle) != ESP_OK) {
        // First boot: retain usable defaults and create the persistent record.
        heltec_settings_save(current_settings);
        return false;
    }

    uint8_t stored_version = 0;
    const bool have_version = nvs_get_u8(handle, "ver", &stored_version) == ESP_OK;
    if (!have_version || stored_version == 0 || stored_version == HELTEC_SETTINGS_VERSION) {
        // Version zero is the original NVS layout. Migrate it once, then use
        // the normal version check on subsequent boots.
        read_settings(handle, current_settings);
        const bool valid_settings = valid(current_settings);
        if (!valid_settings) current_settings = defaults();
        nvs_close(handle);
        if (!have_version || stored_version == 0 || !valid_settings)
            heltec_settings_save(current_settings);
        return true;
    }

    nvs_close(handle);
    // A different schema version is an explicit request for config.h defaults
    // to override the settings previously saved on the device.
    current_settings = defaults();
    heltec_settings_save(current_settings);
    return true;
}

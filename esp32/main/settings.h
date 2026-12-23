#pragma once

#include <stdint.h>

// Runtime settings shared by Wi-Fi, UDP, MQTT, BME280, and the web UI.
// The schema version is stored in NVS and compared with config.h at boot.
struct HeltecSettings {
    char ssid[3][33];
    char psk[3][65];
    char weewx_ip[16];
    uint16_t weewx_port;
    int expected_txid;
    bool mqtt_enabled;
    char mqtt_host[64];
    uint16_t mqtt_port;
    char mqtt_client_id[64];
    char mqtt_username[64];
    char mqtt_password[64];
    char mqtt_base_topic[96];
    uint16_t mqtt_keepalive;
    uint32_t mqtt_retry_ms;
    bool bme_enabled;
};

const HeltecSettings &heltec_settings();
bool heltec_settings_load();
bool heltec_settings_save(const HeltecSettings &settings);

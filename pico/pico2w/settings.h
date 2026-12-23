#ifndef DAVIS_PICO2W_SETTINGS_H
#define DAVIS_PICO2W_SETTINGS_H

#include <stdint.h>

struct DavisSettings {
    char ssid[3][33];
    char psk[3][65];
    bool open[3];
    char weewx_address[16];
    uint16_t weewx_port;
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

const DavisSettings &davis_settings();
bool davis_settings_load();
bool davis_settings_save(const DavisSettings &settings);

#endif // DAVIS_PICO2W_SETTINGS_H

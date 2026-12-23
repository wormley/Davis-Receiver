#pragma once

#include <stddef.h>
#include <stdint.h>

struct ReadingData {
    float temperature_c;
    float humidity;
    float pressure_hpa;
    float wind_speed_mps;
    float wind_direction;
    float rain_rate;
    float uv;
    float solar;
    int rssi;
    uint32_t packets;
    uint32_t lost;
    bool environment_valid;
    bool davis_environment_valid;
    float davis_temperature_c;
    float davis_humidity;
    bool weather_valid;
    char last_packet[32];
};

struct WifiStatus {
    bool connected;
    bool portal_active;
    char ssid[33];
    char ip[16];
    char portal_ssid[33];
    int expected_txid;
};

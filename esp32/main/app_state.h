#pragma once

#include "data_types.h"

void state_reset_readings();
void state_set_environment(float temperature_c, float humidity, float pressure_hpa);
void state_set_davis_environment(float temperature_c, float humidity);
void state_set_weather(float wind_speed_mps, float wind_direction, float rain_rate,
                       float uv, float solar, int rssi, uint32_t packets, uint32_t lost,
                       const char *packet_description);
void state_wifi(const WifiStatus &status);
void state_readings(ReadingData *destination);
void state_wifi_status(WifiStatus *destination);
uint8_t state_next_sequence();

#include "app_state.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static portMUX_TYPE state_mux = portMUX_INITIALIZER_UNLOCKED;
static ReadingData readings;
static WifiStatus wifi_status;
static uint8_t next_sequence = 0;

void state_reset_readings() {
    taskENTER_CRITICAL(&state_mux);
    memset(&readings, 0, sizeof(readings));
    readings.temperature_c = -999.0f;
    readings.humidity = -999.0f;
    readings.pressure_hpa = -999.0f;
    readings.davis_temperature_c = -999.0f;
    readings.davis_humidity = -999.0f;
    readings.wind_speed_mps = -999.0f;
    readings.wind_direction = -999.0f;
    readings.rain_rate = -999.0f;
    readings.uv = -999.0f;
    readings.solar = -999.0f;
    strlcpy(readings.last_packet, "waiting for Davis", sizeof(readings.last_packet));
    taskEXIT_CRITICAL(&state_mux);
}

void state_set_environment(float temperature_c, float humidity, float pressure_hpa) {
    taskENTER_CRITICAL(&state_mux);
    readings.temperature_c = temperature_c;
    readings.humidity = humidity;
    readings.pressure_hpa = pressure_hpa;
    readings.environment_valid = true;
    strlcpy(readings.last_packet, "BME280 sample", sizeof(readings.last_packet));
    taskEXIT_CRITICAL(&state_mux);
}

void state_set_davis_environment(float temperature_c, float humidity) {
    taskENTER_CRITICAL(&state_mux);
    // Davis sends temperature and humidity in separate packet types. Publish
    // a pair only after both have been seen, avoiding a misleading -999 value.
    if (temperature_c > -100.0f && humidity >= 0.0f && humidity <= 100.0f) {
        readings.davis_temperature_c = temperature_c;
        readings.davis_humidity = humidity;
        readings.davis_environment_valid = true;
    }
    taskEXIT_CRITICAL(&state_mux);
}

void state_set_weather(float wind_speed_mps, float wind_direction, float rain_rate,
                       float uv, float solar, int rssi, uint32_t packets, uint32_t lost,
                       const char *packet_description) {
    taskENTER_CRITICAL(&state_mux);
    readings.wind_speed_mps = wind_speed_mps;
    readings.wind_direction = wind_direction;
    readings.rain_rate = rain_rate;
    readings.uv = uv;
    readings.solar = solar;
    readings.rssi = rssi;
    readings.packets = packets;
    readings.lost = lost;
    readings.weather_valid = true;
    strlcpy(readings.last_packet, packet_description, sizeof(readings.last_packet));
    taskEXIT_CRITICAL(&state_mux);
}

void state_wifi(const WifiStatus &status) {
    taskENTER_CRITICAL(&state_mux);
    wifi_status = status;
    taskEXIT_CRITICAL(&state_mux);
}

void state_readings(ReadingData *destination) {
    taskENTER_CRITICAL(&state_mux);
    *destination = readings;
    taskEXIT_CRITICAL(&state_mux);
}

void state_wifi_status(WifiStatus *destination) {
    taskENTER_CRITICAL(&state_mux);
    *destination = wifi_status;
    taskEXIT_CRITICAL(&state_mux);
}

uint8_t state_next_sequence() {
    taskENTER_CRITICAL(&state_mux);
    const uint8_t value = next_sequence++;
    taskEXIT_CRITICAL(&state_mux);
    return value;
}

#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace davis_mqtt_observation {

// Append a comma-separated keyword field without allowing a long payload to
// overwrite the destination buffer. The caller supplies an empty buffer.
inline void append(char *buffer, size_t capacity, const char *format, ...) {
    if (buffer == nullptr || capacity == 0) return;
    const size_t used = strlen(buffer);
    if (used >= capacity) return;
    size_t offset = used;
    if (offset != 0) {
        if (offset + 1 >= capacity) return;
        buffer[offset++] = ',';
        buffer[offset] = '\0';
    }
    va_list args;
    va_start(args, format);
    const int result = vsnprintf(buffer + offset, capacity - offset, format, args);
    va_end(args);
    if (result < 0 || static_cast<size_t>(result) >= capacity - offset)
        buffer[capacity - 1] = '\0';
}

struct Observation {
    float wind_speed = 0;
    float wind_direction = 0;
    float rain_rate = 0;
    float temperature = 0;
    float humidity = 0;
    float uv = -1;
    float radiation = -1;
    bool wind_valid = false;
    bool rain_valid = false;
    bool temperature_valid = false;
    bool humidity_valid = false;
    bool uv_valid = false;
    bool radiation_valid = false;

    void update(const uint8_t *packet, size_t length, int station_type) {
        if (packet == nullptr || length < 5) return;
        uint8_t wind = packet[1];
        if (wind >= 7) ++wind;
        wind_speed = wind * 0.44704f; // Davis mph to m/s
        wind_valid = true;
        if (packet[2] == 0) {
            wind_direction = 0;
        } else if (station_type == 0x10) {
            wind_direction = ((packet[2] << 1) | ((packet[4] & 2) >> 1)) * 0.703125f;
        } else {
            wind_direction = 9.0f + (packet[2] - 1) * 1.341176f;
            if (wind_direction > 345.0f)
                wind_direction = (wind_direction - 345.0f) * 2.0f + 345.0f;
        }
        if (length < 5) return;

        switch (packet[0] >> 4) {
            case 0x4: { // UV index
                const uint16_t value = (static_cast<uint16_t>(packet[3]) << 8 | packet[4]) >> 6;
                if (value < 0x3FF) {
                    uv = value / 50.0f;
                    uv_valid = true;
                }
                break;
            }
            case 0x5: { // seconds between rain tips
                uint16_t value = ((packet[4] & 0x30) << 4) | packet[3];
                if (value == 0x3FF) value = 0;
                else if ((packet[4] & 0x40) == 0) value >>= 4;
                rain_rate = value ? (3600.0f / value) * 0.254f : 0.0f;
                rain_valid = true;
                break;
            }
            case 0x6: { // solar radiation
                const uint16_t value = (static_cast<uint16_t>(packet[3]) << 8 | packet[4]) >> 6;
                if (value < 0x3FE) {
                    radiation = value * 1.757936f;
                    radiation_valid = true;
                }
                break;
            }
            case 0x8: { // signed Fahrenheit in 1/16 degree units
                const int16_t raw = static_cast<int16_t>(
                    (static_cast<uint16_t>(packet[3]) << 8) | packet[4]);
                temperature = ((raw / 16.0f) - 32.0f) * 5.0f / 9.0f;
                temperature_valid = true;
                break;
            }
            case 0xA: { // humidity in tenths of a percent
                const uint16_t raw = ((packet[4] >> 4) << 8) | packet[3];
                if (raw <= 1000) {
                    humidity = raw / 10.0f;
                    humidity_valid = true;
                }
                break;
            }
            default: break;
        }
    }

    void append_keyword(char *buffer, size_t capacity) const {
        if (wind_valid) {
            append(buffer, capacity, "windSpeed=%.3f", wind_speed);
            append(buffer, capacity, "windDir=%.1f", wind_direction);
        }
        if (rain_valid) append(buffer, capacity, "rainRate=%.3f", rain_rate);
        if (temperature_valid) append(buffer, capacity, "outTemp=%.2f", temperature);
        if (humidity_valid) append(buffer, capacity, "outHumidity=%.1f", humidity);
        if (uv_valid) append(buffer, capacity, "UV=%.2f", uv);
        if (radiation_valid) append(buffer, capacity, "radiation=%.2f", radiation);
    }
};

} // namespace davis_mqtt_observation

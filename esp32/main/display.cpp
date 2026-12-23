#include "display.h"

#include <stdio.h>
#include <string.h>
#include "config.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "i2c_bus.h"

namespace {
// 5x7 column font. Lower-case input is rendered as upper-case to keep the
// display small while retaining all labels used by this application.
const uint8_t *glyph(char value) {
    static const uint8_t space[5] = {0, 0, 0, 0, 0};
    static const uint8_t zero[5] = {0x3E, 0x51, 0x49, 0x45, 0x3E};
    static const uint8_t one[5] = {0, 0x42, 0x7F, 0x40, 0};
    static const uint8_t two[5] = {0x42, 0x61, 0x51, 0x49, 0x46};
    static const uint8_t three[5] = {0x21, 0x41, 0x45, 0x4B, 0x31};
    static const uint8_t four[5] = {0x18, 0x14, 0x12, 0x7F, 0x10};
    static const uint8_t five[5] = {0x27, 0x45, 0x45, 0x45, 0x39};
    static const uint8_t six[5] = {0x3C, 0x4A, 0x49, 0x49, 0x30};
    static const uint8_t seven[5] = {0x01, 0x71, 0x09, 0x05, 0x03};
    static const uint8_t eight[5] = {0x36, 0x49, 0x49, 0x49, 0x36};
    static const uint8_t nine[5] = {0x06, 0x49, 0x49, 0x29, 0x1E};
    static const uint8_t A[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};
    static const uint8_t B[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
    static const uint8_t C[5] = {0x3E, 0x41, 0x41, 0x41, 0x22};
    static const uint8_t D[5] = {0x7F, 0x41, 0x41, 0x22, 0x1C};
    static const uint8_t E[5] = {0x7F, 0x49, 0x49, 0x49, 0x41};
    static const uint8_t F[5] = {0x7F, 0x09, 0x09, 0x09, 0x01};
    static const uint8_t G[5] = {0x3E, 0x41, 0x49, 0x49, 0x7A};
    static const uint8_t H[5] = {0x7F, 0x08, 0x08, 0x08, 0x7F};
    static const uint8_t I[5] = {0, 0x41, 0x7F, 0x41, 0};
    static const uint8_t J[5] = {0x20, 0x40, 0x41, 0x3F, 0x01};
    static const uint8_t K[5] = {0x7F, 0x08, 0x14, 0x22, 0x41};
    static const uint8_t L[5] = {0x7F, 0x40, 0x40, 0x40, 0x40};
    static const uint8_t M[5] = {0x7F, 0x02, 0x0C, 0x02, 0x7F};
    static const uint8_t N[5] = {0x7F, 0x04, 0x08, 0x10, 0x7F};
    static const uint8_t O[5] = {0x3E, 0x41, 0x41, 0x41, 0x3E};
    static const uint8_t P[5] = {0x7F, 0x09, 0x09, 0x09, 0x06};
    static const uint8_t Q[5] = {0x3E, 0x41, 0x51, 0x21, 0x5E};
    static const uint8_t R[5] = {0x7F, 0x09, 0x19, 0x29, 0x46};
    static const uint8_t S[5] = {0x46, 0x49, 0x49, 0x49, 0x31};
    static const uint8_t T[5] = {0x01, 0x01, 0x7F, 0x01, 0x01};
    static const uint8_t U[5] = {0x3F, 0x40, 0x40, 0x40, 0x3F};
    static const uint8_t V[5] = {0x1F, 0x20, 0x40, 0x20, 0x1F};
    static const uint8_t W[5] = {0x3F, 0x40, 0x38, 0x40, 0x3F};
    static const uint8_t X[5] = {0x63, 0x14, 0x08, 0x14, 0x63};
    static const uint8_t Y[5] = {0x07, 0x08, 0x70, 0x08, 0x07};
    static const uint8_t Z[5] = {0x61, 0x51, 0x49, 0x45, 0x43};
    static const uint8_t dot[5] = {0, 0x60, 0x60, 0, 0};
    static const uint8_t colon[5] = {0, 0x36, 0x36, 0, 0};
    static const uint8_t dash[5] = {0x08, 0x08, 0x08, 0x08, 0x08};
    static const uint8_t slash[5] = {0x20, 0x10, 0x08, 0x04, 0x02};
    static const uint8_t percent[5] = {0x23, 0x13, 0x08, 0x64, 0x62};
    static const uint8_t unknown[5] = {0x7F, 0x41, 0x41, 0x41, 0x7F};

    if (value >= '0' && value <= '9') {
        static const uint8_t *const digits[] = {zero, one, two, three, four, five, six, seven, eight, nine};
        return digits[value - '0'];
    }
    if (value >= 'a' && value <= 'z') value = static_cast<char>(value - 'a' + 'A');
    if (value >= 'A' && value <= 'Z') {
        static const uint8_t *const letters[] = {A,B,C,D,E,F,G,H,I,J,K,L,M,N,O,P,Q,R,S,T,U,V,W,X,Y,Z};
        return letters[value - 'A'];
    }
    switch (value) {
        case ' ': return space;
        case '.': return dot;
        case ':': return colon;
        case '-': return dash;
        case '/': return slash;
        case '%': return percent;
        default: return unknown;
    }
}
}

bool OledDisplay::begin(i2c_master_bus_handle_t bus) {
    gpio_reset_pin(static_cast<gpio_num_t>(HELTEC_PIN_OLED_RST));
    gpio_set_direction(static_cast<gpio_num_t>(HELTEC_PIN_OLED_RST), GPIO_MODE_OUTPUT);
    gpio_set_level(static_cast<gpio_num_t>(HELTEC_PIN_OLED_RST), 0);
    esp_rom_delay_us(2000);
    gpio_set_level(static_cast<gpio_num_t>(HELTEC_PIN_OLED_RST), 1);
    esp_rom_delay_us(10000);
    device_ = i2c_device_create(bus, HELTEC_OLED_I2C_ADDRESS);
    if (device_ == nullptr) return false;
    const uint8_t init[] = {0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0x00,0x40,0x8D,0x14,
                            0x20,0x00,0xA1,0xC8,0xDA,0x12,0x81,0xCF,0xD9,0xF1,
                            0xDB,0x40,0xA4,0xA6,0xAF};
    for (uint8_t value : init) {
        if (!command(value)) return false;
    }
    clear();
    flush();
    return true;
}

bool OledDisplay::command(uint8_t value) {
    const uint8_t packet[] = {0x00, value};
    return i2c_master_transmit(device_, packet, sizeof(packet), 100) == ESP_OK;
}

bool OledDisplay::data(const uint8_t *value, size_t length) {
    uint8_t packet[129];
    if (length > 128) length = 128;
    packet[0] = 0x40;
    memcpy(packet + 1, value, length);
    return i2c_master_transmit(device_, packet, length + 1, 1000) == ESP_OK;
}

void OledDisplay::clear() {
    memset(framebuffer_, 0, sizeof(framebuffer_));
}

void OledDisplay::pixel(int x, int y) {
    if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
    framebuffer_[x + (y / 8) * 128] |= 1u << (y % 8);
}

void OledDisplay::character(int x, int y, char value) {
    const uint8_t *columns = glyph(value);
    for (int column = 0; column < 5; ++column) {
        for (int row = 0; row < 8; ++row) {
            if (columns[column] & (1u << row)) pixel(x + column, y + row);
        }
    }
}

void OledDisplay::text(int x, int y, const char *value) {
    while (*value != '\0') {
        character(x, y, *value++);
        x += 6;
    }
}

void OledDisplay::flush() {
    if (device_ == nullptr) return;
    command(0x21); command(0); command(127);
    command(0x22); command(0); command(7);
    for (int page = 0; page < 8; ++page) {
        uint8_t row[128];
        memcpy(row, framebuffer_ + page * 128, sizeof(row));
        data(row, sizeof(row));
    }
}

void OledDisplay::readings_page(const ReadingData &r, const WifiStatus &wifi) {
    char line[32];
    clear();
    text(0, 0, "DAVIS RX");
    text(0, 10, wifi.connected ? wifi.ssid : (wifi.portal_active ? wifi.portal_ssid : "NO WIFI"));
    snprintf(line, sizeof(line), "TX %d RSSI %d", wifi.expected_txid, r.rssi);
    text(0, 20, line);
    if (r.environment_valid) {
        snprintf(line, sizeof(line), "T %.1fC H %.1f%%", r.temperature_c, r.humidity);
        text(0, 32, line);
        snprintf(line, sizeof(line), "P %.1f hPa", r.pressure_hpa);
        text(0, 42, line);
    } else if (r.davis_environment_valid) {
        snprintf(line, sizeof(line), "T %.1fC H %.1f%%", r.davis_temperature_c, r.davis_humidity);
        text(0, 32, line);
        text(0, 42, "DAVIS SENSORS");
    } else text(0, 32, "NO ENV DATA");
    if (r.weather_valid) {
        snprintf(line, sizeof(line), "WS %.1f DIR %.0f", r.wind_speed_mps, r.wind_direction);
        text(0, 54, line);
    } else text(0, 54, r.last_packet);
    flush();
}

void OledDisplay::status_page(const ReadingData &r, const WifiStatus &wifi) {
    char line[32];
    clear();
    text(0, 0, "STATUS");
    snprintf(line, sizeof(line), "WIFI %s", wifi.connected ? "UP" : "DOWN");
    text(0, 12, line);
    text(0, 22, wifi.ip[0] ? wifi.ip : "NO IP");
    snprintf(line, sizeof(line), "PACKETS %lu", static_cast<unsigned long>(r.packets));
    text(0, 34, line);
    snprintf(line, sizeof(line), "LOST %lu", static_cast<unsigned long>(r.lost));
    text(0, 44, line);
    text(0, 56, r.last_packet);
    flush();
}

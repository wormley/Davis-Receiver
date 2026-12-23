#include "bme280.h"

#include <math.h>
#include <stdint.h>
#include "i2c_bus.h"

namespace {
uint16_t u16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
int16_t s16(const uint8_t *p) {
    return static_cast<int16_t>(u16(p));
}
int16_t sign_extend_12(uint16_t value) {
    value &= 0x0FFF;
    if (value & 0x0800) value |= 0xF000;
    return static_cast<int16_t>(value);
}
}

bool Bme280::write_register(uint8_t reg, uint8_t value) {
    const uint8_t packet[] = {reg, value};
    return i2c_master_transmit(device_, packet, sizeof(packet), 100) == ESP_OK;
}

bool Bme280::read_registers(uint8_t reg, uint8_t *data, size_t length) {
    return i2c_master_transmit_receive(device_, &reg, 1, data, length, 100) == ESP_OK;
}

bool Bme280::begin(i2c_master_bus_handle_t bus, uint8_t address) {
    device_ = i2c_device_create(bus, address);
    if (device_ == nullptr) return false;
    uint8_t id = 0;
    if (!read_registers(0xD0, &id, 1) || id != 0x60) return false;
    if (!read_registers(0x88, calibration_, sizeof(calibration_)) ||
        !read_registers(0xA1, &humidity_h1_, 1) ||
        !read_registers(0xE1, humidity_calibration_, sizeof(humidity_calibration_))) return false;
    // Normal mode, x2 temperature/pressure, x1 humidity, filter 4, 1 s standby.
    return write_register(0xF2, 0x01) && write_register(0xF4, 0x27) &&
           write_register(0xF5, 0xA0);
}

bool Bme280::read(Bme280Reading *reading) {
    uint8_t data[8];
    if (device_ == nullptr || !read_registers(0xF7, data, sizeof(data))) return false;

    const int32_t pressure_raw = (static_cast<int32_t>(data[0]) << 12) |
                                 (static_cast<int32_t>(data[1]) << 4) | (data[2] >> 4);
    const int32_t temperature_raw = (static_cast<int32_t>(data[3]) << 12) |
                                    (static_cast<int32_t>(data[4]) << 4) | (data[5] >> 4);
    const int32_t humidity_raw = (static_cast<int32_t>(data[6]) << 8) | data[7];

    const double t1 = u16(calibration_);
    const double t2 = s16(calibration_ + 2);
    const double t3 = s16(calibration_ + 4);
    double var_t1 = ((temperature_raw / 16384.0) - (t1 / 1024.0)) * t2;
    double var_t2 = (((temperature_raw / 131072.0) - (t1 / 8192.0)) *
                     ((temperature_raw / 131072.0) - (t1 / 8192.0))) * t3;
    t_fine_ = static_cast<int32_t>(var_t1 + var_t2);
    const double temperature_c = (var_t1 + var_t2) / 5120.0;

    const double p1 = u16(calibration_ + 6);
    const double p2 = s16(calibration_ + 8);
    const double p3 = s16(calibration_ + 10);
    const double p4 = s16(calibration_ + 12);
    const double p5 = s16(calibration_ + 14);
    const double p6 = s16(calibration_ + 16);
    const double p7 = s16(calibration_ + 18);
    const double p8 = s16(calibration_ + 20);
    const double p9 = s16(calibration_ + 22);
    double var_p1 = (t_fine_ / 2.0) - 64000.0;
    double var_p2 = var_p1 * var_p1 * p6 / 32768.0;
    var_p2 = var_p2 + var_p1 * p5 * 2.0;
    var_p2 = var_p2 / 4.0 + p4 * 65536.0;
    var_p1 = (p3 * var_p1 * var_p1 / 524288.0 + p2 * var_p1) / 524288.0;
    var_p1 = (1.0 + var_p1 / 32768.0) * p1;
    if (var_p1 == 0.0) return false;
    double pressure_pa = 1048576.0 - pressure_raw;
    pressure_pa = (pressure_pa - (var_p2 / 4096.0)) * 6250.0 / var_p1;
    var_p1 = p9 * pressure_pa * pressure_pa / 2147483648.0;
    var_p2 = pressure_pa * p8 / 32768.0;
    pressure_pa += (var_p1 + var_p2 + p7) / 16.0;

    const int16_t h2 = s16(humidity_calibration_);
    const int16_t h4 = sign_extend_12((humidity_calibration_[3] << 4) |
                                       (humidity_calibration_[4] & 0x0F));
    const int16_t h5 = sign_extend_12((humidity_calibration_[5] << 4) |
                                       (humidity_calibration_[4] >> 4));
    const int8_t h6 = static_cast<int8_t>(humidity_calibration_[6]);
    double var_h = t_fine_ - 76800.0;
    var_h = ((humidity_raw - (h4 * 64.0 + (h5 / 16384.0) * var_h)) *
             (h2 / 65536.0) *
             (1.0 + (humidity_calibration_[2] / 67108864.0) * var_h *
                    ((h6 / 67108864.0) * var_h + (h5 / 65536.0))));
    var_h *= 1.0 - (humidity_h1_ * var_h / 524288.0);
    if (var_h > 100.0) var_h = 100.0;
    if (var_h < 0.0) var_h = 0.0;

    reading->temperature_c = static_cast<float>(temperature_c);
    reading->humidity = static_cast<float>(var_h);
    reading->pressure_hpa = static_cast<float>(pressure_pa / 100.0);
    return isfinite(reading->temperature_c) && isfinite(reading->humidity) &&
           isfinite(reading->pressure_hpa);
}

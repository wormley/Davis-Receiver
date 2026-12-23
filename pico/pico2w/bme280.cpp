#include "pico2w/bme280.h"

#include <math.h>
#include <string.h>
#include "hardware/gpio.h"

namespace {
uint16_t get_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

int16_t get_s16(const uint8_t *p) {
    return (int16_t)get_u16(p);
}

int16_t sign_extend_12(uint16_t value) {
    value &= 0x0fff;
    if (value & 0x0800) value |= 0xf000;
    return (int16_t)value;
}
} // namespace

Bme280::Bme280(i2c_inst_t *i2c, uint sda_pin, uint scl_pin, uint8_t address)
    : i2c_(i2c), sda_pin_(sda_pin), scl_pin_(scl_pin), address_(address),
      calibrated_(false), t1_(0), p1_(0), t2_(0), t3_(0), p2_(0), p3_(0),
      p4_(0), p5_(0), p6_(0), p7_(0), p8_(0), p9_(0), h1_(0), h3_(0),
      h2_(0), h4_(0), h5_(0), h6_(0), t_fine_(0) {
}

bool Bme280::write_register(uint8_t reg, uint8_t value) {
    uint8_t data[2] = {reg, value};
    return i2c_write_blocking(i2c_, address_, data, 2, false) == 2;
}

bool Bme280::read_registers(uint8_t reg, uint8_t *data, size_t length) {
    return i2c_write_blocking(i2c_, address_, &reg, 1, true) == 1 &&
           i2c_read_blocking(i2c_, address_, data, length, false) == (int)length;
}

bool Bme280::read_calibration(void) {
    // 0x88..0xa1 contains temperature, pressure and H1; 0xe1..0xe7
    // contains the remaining humidity calibration values.
    uint8_t first[26];
    uint8_t second[7];
    if (!read_registers(0x88, first, sizeof(first)) ||
        !read_registers(0xe1, second, sizeof(second))) {
        return false;
    }

    t1_ = get_u16(first + 0);
    t2_ = get_s16(first + 2);
    t3_ = get_s16(first + 4);
    p1_ = get_u16(first + 6);
    p2_ = get_s16(first + 8);
    p3_ = get_s16(first + 10);
    p4_ = get_s16(first + 12);
    p5_ = get_s16(first + 14);
    p6_ = get_s16(first + 16);
    p7_ = get_s16(first + 18);
    p8_ = get_s16(first + 20);
    p9_ = get_s16(first + 22);
    h1_ = first[25];

    h2_ = get_s16(second + 0);
    h3_ = second[2];
    h4_ = sign_extend_12(((uint16_t)second[3] << 4) | (second[4] & 0x0f));
    h5_ = sign_extend_12(((uint16_t)second[5] << 4) | (second[4] >> 4));
    h6_ = (int8_t)second[6];
    calibrated_ = true;
    return true;
}

bool Bme280::begin(void) {
    i2c_init(i2c_, 100 * 1000);
    gpio_set_function(sda_pin_, GPIO_FUNC_I2C);
    gpio_set_function(scl_pin_, GPIO_FUNC_I2C);
    gpio_pull_up(sda_pin_);
    gpio_pull_up(scl_pin_);

    uint8_t chip_id = 0;
    if (!read_registers(0xd0, &chip_id, 1) || chip_id != 0x60) return false;
    if (!read_calibration()) return false;

    // Humidity x4, temperature x4, pressure x4, normal mode. The
    // humidity register must be written before ctrl_meas.
    if (!write_register(0xf2, 0x03) ||
        !write_register(0xf4, 0x6f) ||
        !write_register(0xf5, 0x88)) {
        calibrated_ = false;
        return false;
    }
    return true;
}

bool Bme280::read(float &temperature_c, float &humidity_percent,
                  float &pressure_hpa) {
    if (!calibrated_) return false;

    uint8_t data[8];
    if (!read_registers(0xf7, data, sizeof(data))) return false;

    const int32_t adc_p = ((int32_t)data[0] << 12) |
                          ((int32_t)data[1] << 4) | (data[2] >> 4);
    const int32_t adc_t = ((int32_t)data[3] << 12) |
                          ((int32_t)data[4] << 4) | (data[5] >> 4);
    const int32_t adc_h = ((int32_t)data[6] << 8) | data[7];

    // Bosch BME280 temperature compensation (floating point form).
    const double t1 = t1_;
    double var1 = (((double)adc_t) / 16384.0 - t1 / 1024.0) * t2_;
    double var2 = ((((double)adc_t) / 131072.0 - t1 / 8192.0) *
                   (((double)adc_t) / 131072.0 - t1 / 8192.0)) * t3_;
    t_fine_ = (int32_t)(var1 + var2);
    const double fine = (double)t_fine_;
    temperature_c = (float)(fine / 5120.0);

    // Bosch pressure compensation. The final terms are the P7/P8/P9
    // non-linearity correction from the data sheet.
    var1 = (fine / 2.0) - 64000.0;
    var2 = var1 * var1 * p6_ / 32768.0;
    var2 = var2 + var1 * p5_ * 2.0;
    var2 = var2 / 4.0 + (double)p4_ * 65536.0;
    var1 = ((double)p3_ * var1 * var1 / 524288.0 +
            (double)p2_ * var1) / 524288.0;
    var1 = (1.0 + var1 / 32768.0) * p1_;
    if (var1 == 0.0) return false;
    double pressure = 1048576.0 - (double)adc_p;
    pressure = (pressure - var2 / 4096.0) * 6250.0 / var1;
    var1 = (double)p9_ * pressure * pressure / 2147483648.0;
    var2 = pressure * p8_ / 32768.0;
    pressure = pressure + (var1 + var2 + (double)p7_) / 16.0;
    pressure_hpa = (float)(pressure / 100.0);

    // Bosch humidity compensation, using the temperature fine value.
    double humidity = fine - 76800.0;
    humidity = (adc_h - ((double)h4_ * 64.0 +
                (double)h5_ / 16384.0 * humidity)) *
               ((double)h2_ / 65536.0 * (1.0 + (double)h6_ / 67108864.0 *
                humidity * (1.0 + (double)h3_ / 67108864.0 * humidity)));
    humidity = humidity * (1.0 - (double)h1_ * humidity / 524288.0);
    if (humidity > 100.0) humidity = 100.0;
    if (humidity < 0.0) humidity = 0.0;
    humidity_percent = (float)humidity;

    return isfinite(temperature_c) && isfinite(humidity_percent) &&
           isfinite(pressure_hpa);
}

#ifndef DAVIS_PICO_BME280_H
#define DAVIS_PICO_BME280_H

#include <stdint.h>
#include "hardware/i2c.h"

class Bme280 {
public:
    Bme280(i2c_inst_t *i2c, uint sda_pin, uint scl_pin, uint8_t address);
    bool begin(void);
    bool read(float &temperature_c, float &humidity_percent, float &pressure_hpa);

private:
    i2c_inst_t *i2c_;
    uint sda_pin_;
    uint scl_pin_;
    uint8_t address_;
    bool calibrated_;

    uint16_t t1_, p1_;
    int16_t t2_, t3_;
    int16_t p2_, p3_, p4_, p5_, p6_, p7_, p8_, p9_;
    uint8_t h1_, h3_;
    int16_t h2_, h4_, h5_;
    int8_t h6_;
    int32_t t_fine_;

    bool write_register(uint8_t reg, uint8_t value);
    bool read_registers(uint8_t reg, uint8_t *data, size_t length);
    bool read_calibration(void);
};

#endif // DAVIS_PICO_BME280_H

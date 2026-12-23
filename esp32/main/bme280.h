#pragma once

#include <stddef.h>
#include <stdint.h>
#include "driver/i2c_master.h"

struct Bme280Reading {
    float temperature_c;
    float humidity;
    float pressure_hpa;
};

class Bme280 {
public:
    bool begin(i2c_master_bus_handle_t bus, uint8_t address);
    bool read(Bme280Reading *reading);

private:
    i2c_master_dev_handle_t device_ = nullptr;
    uint8_t calibration_[24] = {};
    uint8_t humidity_calibration_[7] = {};
    uint8_t humidity_h1_ = 0;
    int32_t t_fine_ = 0;

    bool write_register(uint8_t reg, uint8_t value);
    bool read_registers(uint8_t reg, uint8_t *data, size_t length);
};

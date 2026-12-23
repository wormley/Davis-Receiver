#pragma once

#include "driver/i2c_master.h"

bool i2c_bus_create(i2c_master_bus_handle_t *bus);
i2c_master_dev_handle_t i2c_device_create(i2c_master_bus_handle_t bus, uint8_t address);

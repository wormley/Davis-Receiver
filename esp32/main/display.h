#pragma once

#include <stdint.h>
#include "driver/i2c_master.h"
#include "data_types.h"

class OledDisplay {
public:
    bool begin(i2c_master_bus_handle_t bus);
    void clear();
    void flush();
    void text(int x, int y, const char *value);
    void readings_page(const ReadingData &readings, const WifiStatus &wifi);
    void status_page(const ReadingData &readings, const WifiStatus &wifi);

private:
    i2c_master_dev_handle_t device_ = nullptr;
    uint8_t framebuffer_[1024] = {};

    bool command(uint8_t value);
    bool data(const uint8_t *value, size_t length);
    void pixel(int x, int y);
    void character(int x, int y, char value);
};

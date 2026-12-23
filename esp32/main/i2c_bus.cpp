#include "i2c_bus.h"

#include <string.h>
#include "config.h"
#include "esp_log.h"

bool i2c_bus_create(i2c_master_bus_handle_t *bus) {
    i2c_master_bus_config_t config;
    memset(&config, 0, sizeof(config));
    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = static_cast<gpio_num_t>(HELTEC_PIN_I2C_SDA);
    config.scl_io_num = static_cast<gpio_num_t>(HELTEC_PIN_I2C_SCL);
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = 1;
    return i2c_new_master_bus(&config, bus) == ESP_OK;
}

i2c_master_dev_handle_t i2c_device_create(i2c_master_bus_handle_t bus, uint8_t address) {
    i2c_device_config_t config;
    memset(&config, 0, sizeof(config));
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = address;
    config.scl_speed_hz = 100000;
    i2c_master_dev_handle_t device = nullptr;
    if (i2c_master_bus_add_device(bus, &config, &device) != ESP_OK) {
        return nullptr;
    }
    return device;
}

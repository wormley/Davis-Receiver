#include "pico2w/pico_compat.h"

SerialCompat Serial;
PicoSPI SPI;

void PicoSPI::begin(void) {
    spi_init(DAVIS_RFM69_SPI, 1000000);
    gpio_set_function(DAVIS_RFM69_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DAVIS_RFM69_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DAVIS_RFM69_MISO_PIN, GPIO_FUNC_SPI);
}

uint8_t PicoSPI::transfer(uint8_t value) {
    uint8_t received = 0;
    spi_write_read_blocking(DAVIS_RFM69_SPI, &value, &received, 1);
    return received;
}

int freeMemory(void) {
    // The RP2350 port does not need the Feather's heap-watermark diagnostic.
    return 0;
}

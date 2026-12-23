// Small Arduino compatibility layer used by the shared DavisRFM69 driver.
#ifndef DAVIS_PICO_COMPAT_H
#define DAVIS_PICO_COMPAT_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "hardware/sync.h"

#include "pico2w/config.h"

typedef uint8_t byte;
typedef bool boolean;

#ifndef RISING
#define RISING 1
#endif
#ifndef HEX
#define HEX 16
#endif
#ifndef F
#define F(value) value
#endif

#define word(high, low) (((uint16_t)(high) << 8) | (uint16_t)(low))
#define pgm_read_byte(address) (*(const uint8_t *)(address))
#ifndef HIGH
#define HIGH 1
#define LOW 0
#endif
#ifndef OUTPUT
#define OUTPUT 1
#define INPUT 0
#endif

static inline void pinMode(uint pin, uint mode) {
    gpio_init(pin);
    gpio_set_dir(pin, mode);
}
static inline void digitalWrite(uint pin, uint value) {
    gpio_put(pin, value);
}
static inline void compat_no_interrupts(void) {
    (void)save_and_disable_interrupts();
}
static inline void compat_interrupts(void) {
    restore_interrupts(0);
}
#define noInterrupts() compat_no_interrupts()
#define interrupts() compat_interrupts()

static inline uint32_t micros(void) {
    return (uint32_t)time_us_64();
}

// The radio driver uses a small subset of Arduino's Serial API. Keeping this
// here lets the original driver remain shared by the Feather and Pico ports.
class SerialCompat {
public:
    void print(const char *value) { printf("%s", value); }
    void print(char *value) { printf("%s", value); }
    void print(char value) { putchar(value); }
    void print(float value) { printf("%g", (double)value); }
    void print(double value) { printf("%g", value); }
    void print(uint8_t value, int base) {
        if (base == HEX) printf("%x", value);
        else printf("%u", value);
    }
    template <typename T> void print(T value) {
        printf("%lld", (long long)value);
    }
    void println(void) { putchar('\n'); }
    template <typename T> void println(T value) {
        print(value);
        println();
    }
};

extern SerialCompat Serial;

class PicoSPI {
public:
    void begin(void);
    uint8_t transfer(uint8_t value);
};

extern PicoSPI SPI;

// Only used by the optional debug output in the shared radio driver.
int freeMemory(void);

#endif // DAVIS_PICO_COMPAT_H

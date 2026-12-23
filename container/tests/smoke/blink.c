/* Smoke test: plain C, hardware_pio (pioasm generated header) and pico_stdlib. */
#include "pico/stdlib.h"
#include "hardware/pio.h"

#include "blink.pio.h"

int main(void) {
    stdio_init_all();

    const uint LED = PICO_DEFAULT_LED_PIN;
    gpio_init(LED);
    gpio_set_dir(LED, GPIO_OUT);

    /* Blink with the PIO as well, proving pioasm ran and linked. */
    uint offset = pio_add_program(pio0, &blink_program);
    blink_program_init(pio0, 0, offset, LED);

    while (true) {
        gpio_put(LED, 1);
        sleep_ms(250);
        gpio_put(LED, 0);
        sleep_ms(250);
    }
}

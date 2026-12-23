#include "pico2w/bootsel.h"

#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"

// Derived from Raspberry Pi's picoboard/button example (BSD-3-Clause;
// https://github.com/raspberrypi/pico-examples, see portal_dns/LICENSE).
// That example reads BOOTSEL by temporarily making the flash CS pin high
// impedance. The button pulls that pin low. This routine
// must execute from SRAM because XIP is unavailable while CS is floated.
//
// Interrupts are disabled so no interrupt handler can accidentally execute
// from flash during the sample. The native Pico application currently uses
// core 0 only; core 1 must also be prevented from accessing flash while this
// function runs if it is enabled later.
bool __no_inline_not_in_flash_func(davis_bootsel_pressed)() {
    const uint CS_PIN_INDEX = 1;
    const uint32_t flags = save_and_disable_interrupts();

    hw_write_masked(&ioqspi_hw->io[CS_PIN_INDEX].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);

    // No flash-resident function calls or sleep functions are allowed here.
    for (volatile int i = 0; i < 1000; ++i) {
    }

#if PICO_RP2040
    const uint32_t CS_BIT = 1u << 1;
#else
    const uint32_t CS_BIT = SIO_GPIO_HI_IN_QSPI_CSN_BITS;
#endif
    const bool button_state = !(sio_hw->gpio_hi_in & CS_BIT);

    hw_write_masked(&ioqspi_hw->io[CS_PIN_INDEX].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    restore_interrupts(flags);
    return button_state;
}

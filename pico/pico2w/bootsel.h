#ifndef DAVIS_PICO2W_BOOTSEL_H
#define DAVIS_PICO2W_BOOTSEL_H

// Read the BOOTSEL button through the flash chip-select pin. The function runs
// from SRAM and briefly disables interrupts while the QSPI pin is floated.
bool davis_bootsel_pressed();

#endif // DAVIS_PICO2W_BOOTSEL_H

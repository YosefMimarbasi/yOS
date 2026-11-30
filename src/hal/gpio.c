// gpio.c - drive GPIO pins as plain outputs through the SIO block.
#include "hal/gpio.h"
#include "hal/rp2040.h"

void gpio_init_output(uint32_t pin) {
    // Take the GPIO pin-muxing and pad blocks out of reset (no-op if already).
    reg_clear_bits(RESETS_RESET, RESET_IO_BANK0 | RESET_PADS_BANK0);
    while ((MMIO32(RESETS_RESET_DONE) & (RESET_IO_BANK0 | RESET_PADS_BANK0)) !=
           (RESET_IO_BANK0 | RESET_PADS_BANK0)) {
    }

    MMIO32(GPIO_CTRL(pin)) = GPIO_FUNC_SIO; // pin is controlled by software
    MMIO32(SIO_GPIO_OE_SET) = 1u << pin;    // enable the output driver
}

void gpio_put(uint32_t pin, bool value) {
    if (value) {
        MMIO32(SIO_GPIO_OUT_SET) = 1u << pin;
    } else {
        MMIO32(SIO_GPIO_OUT_CLR) = 1u << pin;
    }
}

void gpio_toggle(uint32_t pin) {
    MMIO32(SIO_GPIO_OUT_XOR) = 1u << pin;
}

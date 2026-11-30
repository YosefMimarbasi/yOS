// main.c - Session 1: prove our boot chain works by blinking the LED.
#include <stdint.h>

#include "hal/gpio.h"

// Burn CPU time. "volatile" stops the compiler from deleting the empty loop.
static void busy_wait(uint32_t iterations) {
    for (volatile uint32_t i = 0; i < iterations; i++) {
    }
}

int main(void) {
    gpio_init_output(LED_PIN);
    for (;;) {
        gpio_toggle(LED_PIN);
        busy_wait(200000);
    }
}

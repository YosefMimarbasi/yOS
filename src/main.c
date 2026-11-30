// main.c - Session 2: real clocks, a UART console, and kprintf.
#include <stdint.h>

#include "hal/clocks.h"
#include "hal/gpio.h"
#include "hal/rp2040.h"
#include "hal/timer.h"
#include "hal/uart.h"
#include "lib/kprintf.h"

int main(void) {
    clocks_init();          // 125 MHz from the crystal; must come first
    timer_init();
    uart_init(UART_BAUD);
    gpio_init_output(LED_PIN);

    uint32_t chip = MMIO32(SYSINFO_CHIP_ID);
    kprintf("\nyOS booting\n");
    // uint32_t is "unsigned long" with arm-none-eabi-gcc, hence %lx and %lu.
    kprintf("  chip: part 0x%04lx, revision B%lu\n", (chip >> 12) & 0xffff, chip >> 28);
    kprintf("  clk_sys: %lu Hz\n", (uint32_t)CLK_SYS_HZ);
    kprintf("  uptime: %llu us\n", timer_us());
    kprintf("Type something; it will be echoed back.\n");

    uint64_t next_blink = timer_us();
    for (;;) {
        // Blink without blocking: check the clock instead of busy-waiting,
        // so we can keep polling the UART in between.
        if (timer_us() >= next_blink) {
            gpio_toggle(LED_PIN);
            next_blink += 500000;
        }
        int c = uart_getc_nonblock();
        if (c == '\r') {
            kprintf("\n");
        } else if (c >= 0) {
            uart_putc((char)c);
        }
    }
}

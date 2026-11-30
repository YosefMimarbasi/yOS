// main.c - Session 3: exceptions and interrupts.
//
//   * SysTick fires 1000 times a second; its handler counts milliseconds and
//     blinks the LED, even while main() is asleep.
//   * UART input arrives by interrupt into a ring buffer.
//   * Press 'f' to crash on purpose and see the HardFault report.
#include <stdint.h>

#include "arch/cm0.h"
#include "hal/clocks.h"
#include "hal/gpio.h"
#include "hal/rp2040.h"
#include "hal/timer.h"
#include "hal/uart.h"
#include "kernel/console.h"
#include "lib/kprintf.h"

#define TICK_HZ 1000u

static volatile uint32_t ticks;   // written by the ISR, read by main()

// Overrides the weak systick_handler in the vector table.
void systick_handler(void) {
    ticks++;
    if (ticks % 500 == 0) {
        gpio_toggle(LED_PIN);
    }
}

static void crash_on_purpose(void) {
    kprintf("Executing an undefined instruction...\n");
    __asm volatile("udf #0");   // permanently undefined opcode -> HardFault
}

int main(void) {
    clocks_init();
    timer_init();
    uart_init(UART_BAUD);
    gpio_init_output(LED_PIN);

    uint32_t chip = MMIO32(SYSINFO_CHIP_ID);
    kprintf("\nyOS booting\n");
    kprintf("  chip: part 0x%04lx, revision B%lu\n", (chip >> 12) & 0xffff, chip >> 28);
    kprintf("  clk_sys: %lu Hz\n", (uint32_t)CLK_SYS_HZ);

    console_init();
    nvic_set_priority(IRQ_UART0, PRIO_LOW);
    set_system_priorities(PRIO_LOW, PRIO_LOWEST, PRIO_LOW);
    systick_start(CLK_SYS_HZ / TICK_HZ);   // 125000 cycles = 1 ms
    kprintf("Keys: u = uptime, f = crash, anything else is echoed.\n");

    for (;;) {
        int c;
        while ((c = console_getc_nonblock()) >= 0) {
            if (c == 'u') {
                kprintf("\nuptime: %lu ms (SysTick) / %llu us (TIMER)\n", ticks, timer_us());
            } else if (c == 'f') {
                crash_on_purpose();
            } else if (c == '\r') {
                kprintf("\n");
            } else {
                uart_putc((char)c);
            }
        }

        // Sleep until the next interrupt. The interrupts-off / check / WFI
        // sequence closes a race: if a byte arrived between our last check
        // and the WFI, we would otherwise sleep with input waiting. WFI
        // still wakes on a pending interrupt even with PRIMASK set; the
        // handler then runs as soon as we re-enable interrupts.
        irq_disable();
        if (!console_rx_available()) {
            wfi();
        }
        irq_enable();
    }
}

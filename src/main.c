// main.c - Session 4: several tasks sharing one CPU.
//
// Two "counter" tasks busy-wait (they never give up the CPU voluntarily),
// yet both make progress: SysTick preempts each one after a 10 ms slice.
// The "blink" task shows cooperative multitasking: it yields instead of
// spinning when it has nothing to do.
#include <stdint.h>

#include "arch/cm0.h"
#include "hal/clocks.h"
#include "hal/gpio.h"
#include "hal/rp2040.h"
#include "hal/timer.h"
#include "hal/uart.h"
#include "kernel/console.h"
#include "kernel/sched.h"
#include "kernel/task.h"
#include "lib/kprintf.h"

// Tasks share the UART. If one is preempted halfway through a line, another
// task's text lands in the middle of it. Until we have proper locks
// (session 7), the crude fix is to mask interrupts while printing a line.
#define LOCKED_PRINTF(...)                 \
    do {                                   \
        uint32_t s_ = irq_save();          \
        kprintf(__VA_ARGS__);              \
        irq_restore(s_);                   \
    } while (0)

static void counter_task(void *arg) {
    const char *label = arg;
    for (uint32_t n = 1; n <= 5; n++) {
        LOCKED_PRINTF("[%s] %lu  (t=%lu ms)\n", label, n, sched_ticks());
        timer_delay_us(100000);   // hog the CPU for 100 ms
    }
    LOCKED_PRINTF("[%s] done\n", label);
    // Returning from the entry function ends the task (lr = task_exit).
}

// The keyboard handling from session 3, now as a task of its own.
static void console_task(void *arg) {
    (void)arg;
    LOCKED_PRINTF("Keys: u = uptime, f = crash, anything else is echoed.\n");
    for (;;) {
        int c = console_getc_nonblock();
        if (c < 0) {
            sched_yield();          // no input: don't waste our time slice
        } else if (c == 'u') {
            LOCKED_PRINTF("\nuptime: %lu ms (SysTick)\n", sched_ticks());
        } else if (c == 'f') {
            LOCKED_PRINTF("Executing an undefined instruction...\n");
            __asm volatile("udf #0");
        } else if (c == '\r') {
            LOCKED_PRINTF("\n");
        } else {
            LOCKED_PRINTF("%c", c);
        }
    }
}

static void blink_task(void *arg) {
    (void)arg;
    uint64_t next = timer_us();
    for (;;) {
        if (timer_us() >= next) {
            gpio_toggle(LED_PIN);
            next += 500000;
        }
        sched_yield();   // nothing to do right now: let someone else run
    }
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

    task_create("console", console_task, 0);
    task_create("blink", blink_task, 0);
    task_create("count-A", counter_task, "A");
    task_create("count-B", counter_task, "B");
    kprintf("Starting the scheduler.\n");
    sched_start();   // never returns
}

// main.c - Session 5: priorities, sleeping, and a periodic real-time task.
//
//   prio 1  rt       wakes every 10 ms and measures how late it woke (jitter)
//   prio 3  console  keyboard handling; sleeps between polls
//   prio 4  blink    sleeps 500 ms between LED toggles (no more busy-waiting)
//   prio 5  count-A, count-B   equal priority: they share the CPU round-robin
//   prio 6  hog      never sleeps; runs only when everything above is idle
//   prio 7  idle     runs WFI when there is nothing at all to do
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

// Tasks share the UART. Until we have proper locks (session 7), mask
// interrupts while printing a line so it isn't interleaved with another.
#define LOCKED_PRINTF(...)                 \
    do {                                   \
        uint32_t s_ = irq_save();          \
        kprintf(__VA_ARGS__);              \
        irq_restore(s_);                   \
    } while (0)

static const char *state_name(enum task_state s) {
    switch (s) {
    case TASK_READY:    return "ready";
    case TASK_RUNNING:  return "running";
    case TASK_SLEEPING: return "sleeping";
    default:            return "?";
    }
}

static void print_stats(void) {
    uint32_t now = sched_ticks();
    LOCKED_PRINTF("\nID NAME        PRIO STATE     CPU%%\n");
    for (uint32_t i = 0; i < MAX_TASKS; i++) {
        struct task *t = &task_table[i];
        if (t->state == TASK_UNUSED || t->state == TASK_DEAD) continue;
        LOCKED_PRINTF("%2u %-11s %4u %-9s %3lu\n", t->id, t->name, t->priority,
                      state_name(t->state), now ? t->run_ticks * 100 / now : 0);
    }
}

static void console_task(void *arg) {
    (void)arg;
    LOCKED_PRINTF("Keys: u = uptime, s = task stats, f = crash, anything else is echoed.\n");
    for (;;) {
        int c = console_getc_nonblock();
        if (c < 0) {
            // A yield would not help here: we are the only task at our
            // priority, so we would just be picked again and starve every
            // lower-priority task. Sleep instead. (Session 7 replaces this
            // polling with blocking on a semaphore.)
            sched_sleep(10);
        } else if (c == 'u') {
            LOCKED_PRINTF("\nuptime: %lu ms (SysTick)\n", sched_ticks());
        } else if (c == 's') {
            print_stats();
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
    for (;;) {
        gpio_toggle(LED_PIN);
        sched_sleep(500);
    }
}

static void counter_task(void *arg) {
    const char *label = arg;
    for (uint32_t n = 1; n <= 5; n++) {
        LOCKED_PRINTF("[%s] %lu  (t=%lu ms)\n", label, n, sched_ticks());
        timer_delay_us(100000);   // busy for 100 ms: round-robin with its twin
    }
    LOCKED_PRINTF("[%s] done\n", label);
}

// A periodic task: every 10 ms, check how far the actual wake-up time is
// from the ideal one. Even with the CPU 100% busy with lower-priority work,
// this stays small, because the scheduler preempts them the moment rt wakes.
static void rt_task(void *arg) {
    (void)arg;
    const uint32_t period_ms = 10;
    uint32_t last_wake = sched_ticks();
    uint64_t start_us = timer_us();
    uint32_t worst_us = 0, overruns = 0;

    for (uint32_t n = 1; n <= 300; n++) {
        if (!sched_sleep_until(&last_wake, period_ms)) {
            overruns++;
        }
        int64_t late = (int64_t)(timer_us() - start_us) - (int64_t)n * period_ms * 1000;
        if (late > (int64_t)worst_us) {
            worst_us = (uint32_t)late;
        }
        if (n % 100 == 0) {
            LOCKED_PRINTF("[rt] %lu periods, worst jitter %lu us, overruns %lu\n",
                          n, worst_us, overruns);
        }
    }
}

static void hog_task(void *arg) {
    (void)arg;
    for (;;) {
        // Pure computation, never blocks.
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

    sched_init();
    task_create("rt", rt_task, 0, 1);
    task_create("console", console_task, 0, 3);
    task_create("blink", blink_task, 0, 4);
    task_create("count-A", counter_task, "A", 5);
    task_create("count-B", counter_task, "B", 5);
    task_create("hog", hog_task, 0, 6);
    kprintf("Starting the scheduler.\n");
    sched_start();   // never returns
}

// main.c - Session 7: semaphores, mutexes, and priority inversion.
//
// The console task now blocks on a semaphore until a key arrives (no more
// polling), and all output goes through the interrupt-driven TX buffer.
//
// Press 'i' to watch priority inversion happen, then get fixed by priority
// inheritance. Three tasks share one mutex:
//   H (prio 2) needs the mutex briefly
//   M (prio 5) has nothing to do with the mutex, but computes for 100 ms
//   L (prio 6) holds the mutex for 50 ms of work
// Without inheritance, M preempts L while L holds the lock, so H, the most
// urgent task in the system, ends up waiting for M.
//
// Keys: u = uptime, s = tasks, i = inversion demo, f = crash, x = privilege violation
#include <stdint.h>

#include "hal/clocks.h"
#include "hal/gpio.h"
#include "hal/rp2040.h"
#include "hal/timer.h"
#include "hal/uart.h"
#include "kernel/console.h"
#include "kernel/sched.h"
#include "kernel/task.h"
#include "lib/kprintf.h"
#include "user/syscall.h"
#include "user/ulib.h"

static const char *state_name(uint8_t s) {
    switch (s) {
    case TASK_READY:    return "ready";
    case TASK_RUNNING:  return "running";
    case TASK_SLEEPING: return "sleeping";
    case TASK_BLOCKED:  return "blocked";
    default:            return "?";
    }
}

static void print_tasks(void) {
    uint32_t now = sys_ticks();
    uprintf("\nID NAME        PRIO MODE  STATE     CPU%%\n");
    for (uint32_t i = 0; i < MAX_TASKS; i++) {
        struct task_info ti;
        if (sys_task_info(i, &ti) != 0) continue;
        uprintf("%2u %-11s %4u %-5s %-9s %3lu\n", ti.id, ti.name, ti.priority,
                ti.privileged ? "kern" : "user", state_name(ti.state),
                now ? ti.run_ticks * 100 / now : 0);
    }
}

// Spin until `ms` milliseconds of wall-clock time have passed.
static void busy_ms(uint32_t ms) {
    uint64_t until = sys_uptime_us() + (uint64_t)ms * 1000;
    while (sys_uptime_us() < until) {
    }
}

// Spin until we have used `ms` milliseconds of CPU time. Unlike busy_ms(),
// time spent preempted does not count: this models real computation.
static void work_ms(uint32_t ms) {
    uint32_t start = sys_cpu_time();
    while (sys_cpu_time() - start < ms) {
    }
}

// ---------------------------------------------------------------- inversion demo
// (Plain globals shared by the demo tasks. Fine for now; session 11 shows
// how memory protection would restrict this.)
static int go_low, go_mid, go_high, done;   // semaphore ids
static int demo_mutex;                      // mutex id used in this round
static int demo_inherit;                    // for the report

static void low_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_sem_wait((uint32_t)go_low, WAIT_FOREVER);
        sys_mutex_lock((uint32_t)demo_mutex);
        work_ms(50);                         // critical section
        sys_mutex_unlock((uint32_t)demo_mutex);
        sys_sem_post((uint32_t)done);
    }
}

static void mid_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_sem_wait((uint32_t)go_mid, WAIT_FOREVER);
        work_ms(100);                        // unrelated CPU-heavy work
        sys_sem_post((uint32_t)done);
    }
}

static void high_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_sem_wait((uint32_t)go_high, WAIT_FOREVER);
        uint32_t t0 = sys_ticks();
        sys_mutex_lock((uint32_t)demo_mutex);
        uint32_t waited = sys_ticks() - t0;
        sys_mutex_unlock((uint32_t)demo_mutex);
        uprintf("[inversion] inheritance %s: H waited %lu ms for the mutex\n",
                demo_inherit ? "ON " : "OFF", waited);
        sys_sem_post((uint32_t)done);
    }
}

static void run_inversion_demo(void) {
    for (demo_inherit = 0; demo_inherit <= 1; demo_inherit++) {
        demo_mutex = sys_mutex_create(demo_inherit);
        sys_sem_post((uint32_t)go_low);    // L grabs the mutex...
        sys_sleep(10);
        sys_sem_post((uint32_t)go_high);   // ...H blocks on it...
        sys_sleep(10);
        sys_sem_post((uint32_t)go_mid);    // ...and M arrives.
        for (int i = 0; i < 3; i++) {
            sys_sem_wait((uint32_t)done, WAIT_FOREVER);
        }
    }
}

// ---------------------------------------------------------------- other tasks

static void console_task(void *arg) {
    (void)arg;
    uprintf("Keys: u = uptime, s = tasks, i = inversion demo, f = crash, x = privilege violation\n");
    for (;;) {
        int c = ugetc();          // sleeps until a key arrives
        if (c == 'u') {
            uprintf("\nuptime: %lu ms (SysTick)\n", sys_ticks());
        } else if (c == 's') {
            print_tasks();
        } else if (c == 'i') {
            run_inversion_demo();
        } else if (c == 'f') {
            uprintf("Executing an undefined instruction...\n");
            __asm volatile("udf #0");
        } else if (c == 'x') {
            uprintf("Trying to switch off SysTick from user mode...\n");
            *(volatile uint32_t *)0xe000e010u = 0;   // SYST_CSR: privileged only
            uprintf("...it worked?! (this line should never print)\n");
        } else if (c == '\r') {
            uprintf("\n");
        } else {
            uprintf("%c", c);
        }
    }
}

static void blink_task(void *arg) {
    (void)arg;
    for (;;) {
        sys_led(LED_TOGGLE);
        sys_sleep(500);
    }
}

static void counter_task(void *arg) {
    const char *label = arg;
    for (uint32_t n = 1; n <= 5; n++) {
        uprintf("[%s] %lu  (t=%lu ms)\n", label, n, sys_ticks());
        busy_ms(100);             // round-robin with its twin
    }
    uprintf("[%s] done\n", label);
}

static void rt_task(void *arg) {
    (void)arg;
    const uint32_t period_ms = 10;
    uint32_t last_wake = sys_ticks();
    uint64_t start_us = sys_uptime_us();
    uint32_t worst_us = 0, overruns = 0;

    for (uint32_t n = 1; n <= 300; n++) {
        if (!sys_sleep_until(&last_wake, period_ms)) {
            overruns++;
        }
        int64_t late = (int64_t)(sys_uptime_us() - start_us) - (int64_t)n * period_ms * 1000;
        if (late > (int64_t)worst_us) {
            worst_us = (uint32_t)late;
        }
        if (n % 100 == 0) {
            uprintf("[rt] %lu periods, worst jitter %lu us, overruns %lu\n", n, worst_us, overruns);
        }
    }
}

// Runs first (highest priority), creates the shared semaphores, then exits.
static void setup_task(void *arg) {
    (void)arg;
    go_low = sys_sem_create(0);
    go_mid = sys_sem_create(0);
    go_high = sys_sem_create(0);
    done = sys_sem_create(0);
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

    sched_init();
    console_init();
    task_create("setup", setup_task, 0, 0, TASK_USER);
    task_create("rt", rt_task, 0, 1, TASK_USER);
    task_create("console", console_task, 0, 3, TASK_USER);
    task_create("blink", blink_task, 0, 4, TASK_USER);
    task_create("count-A", counter_task, "A", 5, TASK_USER);
    task_create("count-B", counter_task, "B", 5, TASK_USER);
    task_create("inv-H", high_task, 0, 2, TASK_USER);
    task_create("inv-M", mid_task, 0, 5, TASK_USER);
    task_create("inv-L", low_task, 0, 6, TASK_USER);
    kprintf("Starting the scheduler.\n");
    sched_start();   // never returns
}

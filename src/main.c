// main.c - Session 6: user tasks, privilege, and system calls.
//
// Every task below runs UNPRIVILEGED. It cannot mask interrupts, touch the
// SysTick/NVIC/SCB registers, or call kernel functions directly; it asks the
// kernel through system calls (user/syscall.h). If it misbehaves, the CPU
// faults and the kernel kills just that task.
//
// Keys: u = uptime, s = task list, f = crash (undefined instruction),
//       x = try to stop SysTick from user mode (privilege violation).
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

static void console_task(void *arg) {
    (void)arg;
    uprintf("Keys: u = uptime, s = tasks, f = crash, x = privilege violation\n");
    for (;;) {
        int c = sys_getc();
        if (c < 0) {
            sys_sleep(10);
        } else if (c == 'u') {
            uprintf("\nuptime: %lu ms (SysTick)\n", sys_ticks());
        } else if (c == 's') {
            print_tasks();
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
        uint64_t until = sys_uptime_us() + 100000;
        while (sys_uptime_us() < until) {
            // busy for 100 ms: round-robin with its twin
        }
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
    task_create("rt", rt_task, 0, 1, TASK_USER);
    task_create("console", console_task, 0, 3, TASK_USER);
    task_create("blink", blink_task, 0, 4, TASK_USER);
    task_create("count-A", counter_task, "A", 5, TASK_USER);
    task_create("count-B", counter_task, "B", 5, TASK_USER);
    kprintf("Starting the scheduler.\n");
    sched_start();   // never returns
}

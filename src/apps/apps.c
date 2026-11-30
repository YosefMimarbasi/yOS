// apps.c - small user programs. Each one is just a function that runs as an
// unprivileged task and talks to the kernel only through system calls.
#include <stddef.h>

#include "apps/apps.h"
#include "lib/string.h"
#include "user/syscall.h"
#include "user/ulib.h"

// Spin until `ms` milliseconds of wall-clock time have passed.
static void busy_ms(uint32_t ms) {
    uint64_t until = sys_uptime_us() + (uint64_t)ms * 1000;
    while (sys_uptime_us() < until) {
    }
}

// blink [period_ms]: toggle the LED forever.
static void app_blink(void *arg) {
    uint32_t period = arg ? (uint32_t)arg : 500;
    for (;;) {
        sys_led(LED_TOGGLE);
        sys_sleep(period);
    }
}

// counter [n]: print five numbered lines, busy-waiting 100 ms between them.
// Start two at the same priority to watch round-robin time slicing.
static void app_counter(void *arg) {
    uint32_t id = (uint32_t)arg;
    for (uint32_t n = 1; n <= 5; n++) {
        uprintf("[counter %lu] %lu  (t=%lu ms)\n", id, n, sys_ticks());
        busy_ms(100);
    }
    uprintf("[counter %lu] done\n", id);
}

// rt [periods]: a periodic 10 ms task that measures its own wake-up jitter.
static void app_rt(void *arg) {
    uint32_t periods = arg ? (uint32_t)arg : 300;
    const uint32_t period_ms = 10;
    uint32_t last_wake = sys_ticks();
    uint64_t start_us = sys_uptime_us();
    uint32_t worst_us = 0, overruns = 0;

    for (uint32_t n = 1; n <= periods; n++) {
        if (!sys_sleep_until(&last_wake, period_ms)) {
            overruns++;
        }
        int64_t late = (int64_t)(sys_uptime_us() - start_us) - (int64_t)n * period_ms * 1000;
        if (late > (int64_t)worst_us) {
            worst_us = (uint32_t)late;
        }
        if (n % 100 == 0 || n == periods) {
            uprintf("[rt] %lu periods, worst jitter %lu us, overruns %lu\n", n, worst_us, overruns);
        }
    }
}

// hog: compute forever. Lower-priority tasks starve; higher ones don't care.
static void app_hog(void *arg) {
    (void)arg;
    for (;;) {
    }
}

// crash: execute an undefined instruction. The kernel kills just this task.
static void app_crash(void *arg) {
    (void)arg;
    uprintf("crash: executing an undefined instruction\n");
    __asm volatile("udf #0");
}

// badptr: touch a system register from user mode (privilege violation).
static void app_badptr(void *arg) {
    (void)arg;
    uprintf("badptr: trying to switch off SysTick from user mode\n");
    *(volatile uint32_t *)0xe000e010u = 0;   // SYST_CSR
    uprintf("badptr: ...it worked?! (should never print)\n");
}

// badsys: hand the kernel a pointer into kernel memory. The system call
// refuses (E_FAULT) instead of leaking or corrupting kernel data.
static void app_badsys(void *arg) {
    (void)arg;
    const char *kernel_ram = (const char *)0x20000000;
    int r = sys_write(kernel_ram, 16);
    uprintf("badsys: sys_write(kernel address) returned %d (E_FAULT = %d)\n", r, E_FAULT);
}

const struct app app_table[] = {
    {"blink",   app_blink,   4, "toggle the LED every [arg] ms (default 500)"},
    {"counter", app_counter, 5, "print 5 lines, busy 100 ms each; arg = label"},
    {"rt",      app_rt,      1, "10 ms periodic task; reports jitter"},
    {"hog",     app_hog,     6, "burn CPU forever"},
    {"crash",   app_crash,   4, "undefined instruction -> HardFault"},
    {"badptr",  app_badptr,  4, "privileged register access -> HardFault"},
    {"badsys",  app_badsys,  4, "pass a kernel pointer to a system call"},
    {"vmdemo",  app_vmdemo,  5, "touch [arg] virtual pages (default 8)"},
    {"vmsegv",  app_vmsegv,  5, "read an unmapped virtual address"},
    {"vmro",    app_vmro,    5, "write to a read-only page"},
    {"thrash",  app_thrash,  5, "sweep a working set of [arg] pages"},
    {"hotcold", app_hotcold, 5, "hot/cold access pattern: fifo vs clock"},
};
const uint32_t app_count = sizeof app_table / sizeof app_table[0];

const struct app *app_find(const char *name) {
    for (uint32_t i = 0; i < app_count; i++) {
        if (strcmp(app_table[i].name, name) == 0) {
            return &app_table[i];
        }
    }
    return NULL;
}

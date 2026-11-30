// syscall.c - the kernel side of system calls.
//
// A task executes "svc #n". The CPU switches to handler mode (privileged,
// main stack), pushes r0-r3/r12/lr/pc/xpsr onto the task's stack, and jumps
// to svc_handler(). We find that exception frame, read n out of the SVC
// instruction itself, run the matching kernel function with the task's
// r0-r3 as arguments, and store the result back into the frame's r0.
//
// The SVC exception has the same priority as SysTick and the UART interrupt,
// so none of them can interrupt each other: the kernel is never re-entered
// halfway through updating its lists. PendSV (lowest) switches tasks only
// after all of them have finished.
#include <stdbool.h>
#include <stdint.h>

#include "hal/gpio.h"
#include "hal/timer.h"
#include "hal/uart.h"
#include "kernel/console.h"
#include "kernel/sched.h"
#include "kernel/syscall_numbers.h"
#include "kernel/task.h"
#include "lib/string.h"
#include "user/syscall.h"

// ---------------------------------------------------------------- pointer checks
// Never trust a pointer from user code: a buggy or malicious task could pass
// the address of kernel data and trick the kernel into overwriting it.
// Unprivileged tasks may only pass pointers into their own stack (read or
// write) or into flash (read only: string literals, const tables).

extern uint32_t __flash_end;   // linker script

static bool user_range_ok(const void *ptr, uint32_t len, bool write) {
    struct task *t = current_task;
    uintptr_t a = (uintptr_t)ptr;
    if (a + len < a) {
        return false;                                   // wraps around 2^32
    }
    if (t->privileged) {
        return true;
    }
    uintptr_t lo = (uintptr_t)t->stack_base;
    if (a >= lo && a + len <= lo + STACK_SIZE) {
        return true;                                    // own stack
    }
    if (!write && a >= 0x10000000u && a + len <= (uintptr_t)&__flash_end) {
        return true;                                    // flash
    }
    return false;
}

// ---------------------------------------------------------------- implementations
// Each takes up to four arguments (the task's r0-r3) and returns r0.
// Errors are reported as negative numbers.
#define E_FAULT ((uint32_t)-14)   // bad pointer (same number as Linux's EFAULT)

static uint32_t do_yield(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    (void)a; (void)b; (void)c; (void)d;
    sched_yield();
    return 0;
}

static uint32_t do_sleep(uint32_t ms, uint32_t b, uint32_t c, uint32_t d) {
    (void)b; (void)c; (void)d;
    sched_sleep(ms);
    return 0;
}

static uint32_t do_sleep_until(uint32_t last, uint32_t period, uint32_t c, uint32_t d) {
    (void)c; (void)d;
    if (!user_range_ok((void *)last, sizeof(uint32_t), true)) {
        return E_FAULT;
    }
    return sched_sleep_until((uint32_t *)last, period);
}

static uint32_t do_exit(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    (void)a; (void)b; (void)c; (void)d;
    sched_kill_current();   // PendSV switches away after we return
    return 0;
}

static uint32_t do_ticks(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    (void)a; (void)b; (void)c; (void)d;
    return sched_ticks();
}

static uint32_t do_write(uint32_t buf, uint32_t len, uint32_t c, uint32_t d) {
    (void)c; (void)d;
    if (!user_range_ok((void *)buf, len, false)) {
        return E_FAULT;
    }
    const char *s = (const char *)buf;
    for (uint32_t i = 0; i < len; i++) {
        if (s[i] == '\n') {
            uart_putc('\r');
        }
        uart_putc(s[i]);
    }
    return len;
}

static uint32_t do_getc(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    (void)a; (void)b; (void)c; (void)d;
    return (uint32_t)console_getc_nonblock();
}

static uint32_t do_led(uint32_t op, uint32_t b, uint32_t c, uint32_t d) {
    (void)b; (void)c; (void)d;
    if (op == LED_TOGGLE) {
        gpio_toggle(LED_PIN);
    } else {
        gpio_put(LED_PIN, op == LED_ON);
    }
    return 0;
}

static uint32_t do_task_info(uint32_t index, uint32_t out, uint32_t c, uint32_t d) {
    (void)c; (void)d;
    if (!user_range_ok((void *)out, sizeof(struct task_info), true)) {
        return E_FAULT;
    }
    if (index >= MAX_TASKS) {
        return (uint32_t)-1;
    }
    const struct task *t = &task_table[index];
    if (t->state == TASK_UNUSED || t->state == TASK_DEAD) {
        return (uint32_t)-1;
    }
    struct task_info *info = (struct task_info *)out;
    info->id = t->id;
    info->priority = t->priority;
    info->state = (uint8_t)t->state;
    info->privileged = t->privileged;
    memcpy(info->name, t->name, sizeof info->name);
    info->run_ticks = t->run_ticks;
    return 0;
}

typedef uint32_t (*syscall_fn)(uint32_t, uint32_t, uint32_t, uint32_t);

static const syscall_fn syscall_table[SYS_COUNT] = {
    [SYS_YIELD]       = do_yield,
    [SYS_SLEEP]       = do_sleep,
    [SYS_SLEEP_UNTIL] = do_sleep_until,
    [SYS_EXIT]        = do_exit,
    [SYS_TICKS]       = do_ticks,
    [SYS_WRITE]       = do_write,
    [SYS_GETC]        = do_getc,
    [SYS_LED]         = do_led,
    [SYS_TASK_INFO]   = do_task_info,
    [SYS_UPTIME_US]   = 0,          // special-cased below: returns 64 bits
};

// ---------------------------------------------------------------- dispatch

// frame[0..3] = r0-r3, frame[6] = return address (just after the SVC).
void svc_dispatch(uint32_t *frame) {
    // The SVC instruction is 16 bits: 0xDFnn, stored little-endian, so the
    // byte at (return address - 2) is the immediate n.
    uint8_t n = ((const uint8_t *)frame[6])[-2];

    if (n == SYS_UPTIME_US) {
        uint64_t us = timer_us();       // 64-bit results come back in r0:r1
        frame[0] = (uint32_t)us;
        frame[1] = (uint32_t)(us >> 32);
    } else if (n < SYS_COUNT && syscall_table[n]) {
        frame[0] = syscall_table[n](frame[0], frame[1], frame[2], frame[3]);
    } else {
        frame[0] = (uint32_t)-1;        // unknown system call
    }
}

// Assembly entry: work out which stack holds the frame (EXC_RETURN bit 2),
// call svc_dispatch(frame), then return from the exception.
__attribute__((naked)) void svc_handler(void) {
    __asm volatile(
        "movs r0, #4          \n"
        "mov  r1, lr          \n"
        "tst  r0, r1          \n"
        "beq  1f              \n"
        "mrs  r0, psp         \n"
        "b    2f              \n"
        "1:                   \n"
        "mrs  r0, msp         \n"
        "2:                   \n"
        "push {lr}            \n"
        "bl   svc_dispatch    \n"
        "pop  {pc}            \n");   // popping EXC_RETURN into pc = exception return
}

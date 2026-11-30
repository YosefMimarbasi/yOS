// ulib.c - user-side helpers.
//
// kvsnprintf() only touches its arguments and its own stack, never kernel
// state, so unprivileged code may call it directly; no system call needed.
#include <stdarg.h>

#include "lib/kprintf.h"
#include "user/syscall.h"
#include "user/ulib.h"

void uwrite(const char *buf, uint32_t len) {
    while (len > 0) {
        int n = sys_write(buf, len);
        if (n == E_AGAIN) {
            continue;            // we slept until the buffer drained; retry
        }
        if (n < 0) {
            return;              // E_FAULT etc.: give up
        }
        buf += n;
        len -= (uint32_t)n;
    }
}

void uprintf(const char *fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 1) {
        n = sizeof buf - 1;      // output was truncated
    }
    uwrite(buf, (uint32_t)n);
}

int ugetc(void) {
    // The RX semaphore counts received bytes: waiting on it means "sleep
    // until there is at least one byte for me". After that, a byte is
    // guaranteed to be in the buffer.
    sys_sem_wait(SEM_CONSOLE_RX, WAIT_FOREVER);
    return sys_getc();
}

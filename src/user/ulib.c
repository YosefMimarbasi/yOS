// ulib.c - user-side helpers.
//
// kvsnprintf() only touches its arguments and its own stack, never kernel
// state, so unprivileged code may call it directly; no system call needed.
#include <stdarg.h>

#include "lib/kprintf.h"
#include "user/syscall.h"
#include "user/ulib.h"

void uprintf(const char *fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 1) {
        n = sizeof buf - 1;      // output was truncated
    }
    sys_write(buf, (uint32_t)n);
}

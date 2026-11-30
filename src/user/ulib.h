// ulib.h - convenience functions for user tasks, built on system calls.
#ifndef USER_ULIB_H
#define USER_ULIB_H

#include <stdint.h>

// Format into a buffer on the caller's stack, then hand the whole line to
// the kernel in ONE sys_write. The kernel queues it as a unit, so lines from
// different tasks never mix.
void uprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Write all of buf, retrying whenever the kernel says "try again".
void uwrite(const char *buf, uint32_t len);

// Wait (without using any CPU) for the next character from the console.
int ugetc(void);

#endif

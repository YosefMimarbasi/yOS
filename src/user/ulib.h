// ulib.h - convenience functions for user tasks, built on system calls.
#ifndef USER_ULIB_H
#define USER_ULIB_H

// Format into a buffer on the caller's stack, then hand the whole line to
// the kernel in ONE sys_write. The kernel writes it out without being
// interrupted by other tasks, so lines from different tasks never mix.
void uprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif

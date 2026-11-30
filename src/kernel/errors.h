// errors.h - error codes returned (as negative numbers) by system calls.
// Shared by the kernel and user code. The values match Linux's errno.h.
#ifndef KERNEL_ERRORS_H
#define KERNEL_ERRORS_H

#define E_PERM      (-1)    // operation not permitted (e.g. unlock a mutex you don't own)
#define E_AGAIN     (-11)   // try again (would block / was woken to retry)
#define E_NOMEM     (-12)   // out of memory
#define E_FAULT     (-14)   // bad pointer passed to the kernel
#define E_INVAL     (-22)   // invalid argument
#define E_DEADLK    (-35)   // would deadlock (locking a mutex you already hold)
#define E_TIMEDOUT  (-110)  // waited too long

#endif

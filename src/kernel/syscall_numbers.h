// syscall_numbers.h - the contract between user code and the kernel.
//
// Each system call is identified by the 8-bit immediate in its "svc #n"
// instruction. These must be plain #defines (not an enum) because the user
// wrappers paste them into assembly text.
#ifndef KERNEL_SYSCALL_NUMBERS_H
#define KERNEL_SYSCALL_NUMBERS_H

#define SYS_YIELD        0
#define SYS_SLEEP        1
#define SYS_SLEEP_UNTIL  2
#define SYS_EXIT         3
#define SYS_TICKS        4
#define SYS_WRITE        5
#define SYS_GETC         6
#define SYS_LED          7
#define SYS_TASK_INFO    8
#define SYS_UPTIME_US    9

#define SYS_COUNT        10

#endif

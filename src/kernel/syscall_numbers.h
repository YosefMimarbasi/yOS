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
#define SYS_SEM_CREATE   10
#define SYS_SEM_WAIT     11
#define SYS_SEM_POST     12
#define SYS_MUTEX_CREATE 13
#define SYS_MUTEX_LOCK   14
#define SYS_MUTEX_UNLOCK 15
#define SYS_CPU_TIME     16
#define SYS_SPAWN        17
#define SYS_KILL         18
#define SYS_SEM_DESTROY  19
#define SYS_MUTEX_DESTROY 20
#define SYS_VM_ALLOC     21
#define SYS_VM_READ      22
#define SYS_VM_WRITE     23
#define SYS_VM_PROTECT   24
#define SYS_VM_STAT      25
#define SYS_VM_PTE       26
#define SYS_SELF         27
#define SYS_VM_CTL       28
#define SYS_MEMINFO      29

#define SYS_COUNT        30

#endif

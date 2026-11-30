// sched.h - the scheduler: decides which task runs next.
#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H

#include <stdint.h>

#include "kernel/task.h"

extern struct task *current_task;   // the task on the CPU (used by switch.S)

void sched_add(struct task *t);      // make a new task runnable
__attribute__((noreturn)) void sched_start(void);   // start multitasking
void sched_yield(void);              // give up the CPU voluntarily
__attribute__((noreturn)) void sched_exit_current(void);   // end the calling task
uint32_t sched_ticks(void);          // milliseconds since sched_start()

#endif

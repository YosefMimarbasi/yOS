// sched.h - the scheduler: decides which task runs next.
#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H

#include <stdbool.h>
#include <stdint.h>

#include "kernel/errors.h"
#include "kernel/task.h"

extern struct task *current_task;   // the task on the CPU (used by switch.S)

void sched_init(void);               // call once, before creating tasks
void sched_add(struct task *t);      // make a new task runnable
__attribute__((noreturn)) void sched_start(void);   // start multitasking
void sched_yield(void);              // give up the CPU voluntarily
void sched_sleep(uint32_t ms);       // block for (at least) ms milliseconds

// Periodic tasks: sleep until *last_wake + period, then advance *last_wake.
// Using an absolute deadline (instead of sleep(period)) means time spent
// working doesn't accumulate as drift. Returns false if the deadline had
// already passed (an "overrun").
bool sched_sleep_until(uint32_t *last_wake, uint32_t period);

// Blocking primitives for sync.c and drivers (kernel context only).
// sched_block() puts the current task in `queue` (sorted by priority); the
// switch happens when the current handler returns. A waker later chooses
// the value the blocked system call returns.
void sched_block(struct list_node *queue, uint32_t timeout_ms);
struct task *sched_wake_one(struct list_node *queue, uint32_t result);
void sched_wake_all(struct list_node *queue, uint32_t result);
void sched_set_priority(struct task *t, uint8_t prio);

void sched_kill_current(void);       // end the running task (handler mode only)
void sched_kill(struct task *t);     // end any task
uint32_t sched_ticks(void);          // milliseconds since sched_start()
uint32_t sched_idle_ticks(void);     // how many of those the idle task ran

#endif

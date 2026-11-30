// task.h - the task control block (TCB): everything the kernel knows about
// one thread of execution.
#ifndef KERNEL_TASK_H
#define KERNEL_TASK_H

#include <stdint.h>

#include "kernel/kernel.h"
#include "lib/list.h"

typedef void (*task_entry_t)(void *arg);

enum task_state {
    TASK_UNUSED = 0,   // free slot in the task table
    TASK_READY,        // runnable, waiting in a ready queue for the CPU
    TASK_RUNNING,      // currently on the CPU (in no queue)
    TASK_SLEEPING,     // in the sleep list until wake_tick
    TASK_DEAD,         // finished; slot is reclaimed by the scheduler
};

struct task {
    // Saved stack pointer. MUST stay the first member: switch.S finds it at
    // offset 0 of the TCB without knowing anything else about the struct.
    uint32_t *sp;

    struct list_node node;    // links the task into exactly one queue
    enum task_state state;
    uint8_t id;
    uint8_t priority;         // 0 = most urgent
    uint8_t privileged;       // 1 = kernel task, 0 = user task (CONTROL.nPRIV)
    char name[12];
    uint32_t *stack_base;     // lowest address of this task's stack
    uint32_t wake_tick;       // when SLEEPING: the tick to wake up at
    uint32_t run_ticks;       // CPU time used, in ticks (for statistics)
};

#define TASK_USER       0u   // runs unprivileged: must use system calls
#define TASK_PRIVILEGED 1u   // runs privileged: kernel-internal tasks only

// Create a task that will run entry(arg) at the given priority.
// Returns NULL if the table is full.
struct task *task_create(const char *name, task_entry_t entry, void *arg,
                         uint8_t priority, uint32_t flags);

extern struct task task_table[MAX_TASKS];

#endif

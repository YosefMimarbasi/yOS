// task.h - the task control block (TCB): everything the kernel knows about
// one thread of execution.
#ifndef KERNEL_TASK_H
#define KERNEL_TASK_H

#include <stdint.h>

#include "kernel/kernel.h"

typedef void (*task_entry_t)(void *arg);

enum task_state {
    TASK_UNUSED = 0,   // free slot in the task table
    TASK_READY,        // runnable, waiting for the CPU
    TASK_RUNNING,      // currently on the CPU
    TASK_DEAD,         // finished; slot is reclaimed by the scheduler
};

struct task {
    // Saved stack pointer. MUST stay the first member: switch.S finds it at
    // offset 0 of the TCB without knowing anything else about the struct.
    uint32_t *sp;

    struct task *next;        // circular list of runnable tasks
    enum task_state state;
    uint8_t id;
    char name[12];
    uint32_t *stack_base;     // lowest address of this task's stack
};

// Create a task that will run entry(arg). Returns NULL if the table is full.
struct task *task_create(const char *name, task_entry_t entry, void *arg);

// Called automatically when a task's entry function returns.
void task_exit(void);

extern struct task task_table[MAX_TASKS];

#endif

// task.h - the task control block (TCB): everything the kernel knows about
// one thread of execution.
#ifndef KERNEL_TASK_H
#define KERNEL_TASK_H

#include <stdbool.h>
#include <stdint.h>

#include "kernel/kernel.h"
#include "lib/list.h"

typedef void (*task_entry_t)(void *arg);

enum task_state {
    TASK_UNUSED = 0,   // free slot in the task table
    TASK_READY,        // runnable, waiting in a ready queue for the CPU
    TASK_RUNNING,      // currently on the CPU (in no queue)
    TASK_SLEEPING,     // in the sleep list until wake_tick
    TASK_BLOCKED,      // in a wait queue (semaphore, mutex, console output)
    TASK_DEAD,         // finished; slot is reclaimed by the scheduler
};

struct mutex;

struct task {
    // Saved stack pointer. MUST stay the first member: switch.S finds it at
    // offset 0 of the TCB without knowing anything else about the struct.
    uint32_t *sp;

    struct list_node node;        // ready queue OR wait queue membership
    struct list_node sleep_node;  // sleep list membership (sleep or timeout)
    enum task_state state;
    uint8_t id;
    uint8_t priority;             // effective priority (may be boosted)
    uint8_t base_priority;        // priority the task was created with
    uint8_t privileged;           // 1 = kernel task, 0 = user task (CONTROL.nPRIV)
    char name[12];
    uint32_t *stack_base;         // lowest address of this task's stack
    uint32_t wake_tick;           // when in the sleep list: the tick to wake at
    uint32_t run_ticks;           // CPU time used, in ticks (for statistics)

    // Blocking support
    struct list_node *wait_queue; // the queue we are blocked in, or NULL
    struct mutex *blocked_on;     // the mutex we are waiting for, or NULL
    struct list_node held_mutexes;// mutexes we own (for priority inheritance)
    uint32_t *svc_frame;          // exception frame of our latest system call
};

#define TASK_USER       0u   // runs unprivileged: must use system calls
#define TASK_PRIVILEGED 1u   // runs privileged: kernel-internal tasks only

// Create a task that will run entry(arg) at the given priority.
// Returns NULL if the table is full.
struct task *task_create(const char *name, task_entry_t entry, void *arg,
                         uint8_t priority, uint32_t flags);

// Deepest stack usage so far, in bytes.
uint32_t task_stack_used(const struct task *t);

// Has the task written into the red zone at the bottom of its stack?
bool task_stack_overflowed(const struct task *t);

uint32_t *task_stacks_base(void);   // start of the stack pool (for "mem")

extern struct task task_table[MAX_TASKS];

#endif

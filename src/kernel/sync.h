// sync.h - semaphores and mutexes.
#ifndef KERNEL_SYNC_H
#define KERNEL_SYNC_H

#include <stdbool.h>
#include <stdint.h>

#include "kernel/errors.h"
#include "kernel/task.h"
#include "lib/list.h"

// A counting semaphore: count = how many "units" are available.
// wait() takes one (blocking if there are none), post() returns one.
struct semaphore {
    bool used;
    int32_t count;
    struct list_node waiters;     // blocked tasks, most urgent first
};

// A mutex: a lock with an owner. Only the owner may unlock it, which is
// what makes priority inheritance possible: we know whom to boost.
struct mutex {
    bool used;
    bool inherit;                 // apply priority inheritance?
    struct task *owner;           // NULL when unlocked
    struct list_node waiters;
    struct list_node held_node;   // links into owner->held_mutexes
};

// Kernel-internal API. All of these run in kernel context (system call or
// interrupt handler), never directly from user tasks.
int  sem_create(int32_t initial);                  // returns id, or -1
struct semaphore *sem_get(uint32_t id);            // NULL if invalid
uint32_t sem_wait(struct semaphore *s, uint32_t timeout_ms, bool may_block);
void sem_post(struct semaphore *s);                // safe from interrupt handlers
uint32_t sem_destroy(struct semaphore *s);

int  mutex_create(bool inherit);                   // returns id, or -1
struct mutex *mutex_get(uint32_t id);
uint32_t mutex_lock(struct mutex *m);
uint32_t mutex_unlock(struct mutex *m);
uint32_t mutex_destroy(struct mutex *m);

void sync_release_all(struct task *t);             // called when t dies
void sync_waiter_left(struct mutex *m);            // a blocked waiter was killed

#endif

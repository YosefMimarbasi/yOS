// sync.c - semaphores and mutexes with priority inheritance.
//
// Kernel objects live in kernel memory; user tasks refer to them by small
// integer ids ("handles"), never by pointer. A task cannot forge a pointer
// to kernel data that way, and the kernel can validate every id.
//
// Mutual exclusion inside the kernel itself comes for free: these functions
// only run inside the SVC handler or an interrupt handler at the same
// priority, and those never interrupt one another.
#include <stddef.h>

#include "kernel/sched.h"
#include "kernel/sync.h"

static struct semaphore semaphores[MAX_SEMAPHORES];
static struct mutex mutexes[MAX_MUTEXES];

// ---------------------------------------------------------------- semaphores

int sem_create(int32_t initial) {
    for (uint32_t i = 0; i < MAX_SEMAPHORES; i++) {
        if (!semaphores[i].used) {
            semaphores[i].used = true;
            semaphores[i].count = initial;
            list_init(&semaphores[i].waiters);
            return (int)i;
        }
    }
    return -1;
}

struct semaphore *sem_get(uint32_t id) {
    return (id < MAX_SEMAPHORES && semaphores[id].used) ? &semaphores[id] : NULL;
}

// Returns 0 if a unit was taken. Otherwise either fails with E_AGAIN
// (may_block == false) or blocks the caller; the value its system call
// finally returns is then decided by whoever wakes it: 0 from sem_post(), or
// E_TIMEDOUT from the tick handler.
uint32_t sem_wait(struct semaphore *s, uint32_t timeout_ms, bool may_block) {
    if (s->count > 0) {
        s->count--;
        return 0;
    }
    if (!may_block) {
        return E_AGAIN;
    }
    sched_block(&s->waiters, timeout_ms);
    return E_AGAIN;   // placeholder; overwritten when we are woken
}

// Only an idle semaphore can be destroyed: nobody may be waiting on it.
uint32_t sem_destroy(struct semaphore *s) {
    if (!list_empty(&s->waiters)) {
        return (uint32_t)E_AGAIN;
    }
    s->used = false;
    return 0;
}

void sem_post(struct semaphore *s) {
    // If someone is waiting, hand the unit straight to the most urgent
    // waiter instead of incrementing the count; otherwise a third task
    // could sneak in and take it before the waiter runs.
    if (!sched_wake_one(&s->waiters, 0)) {
        s->count++;
    }
}

// ---------------------------------------------------------------- mutexes

int mutex_create(bool inherit) {
    for (uint32_t i = 0; i < MAX_MUTEXES; i++) {
        if (!mutexes[i].used) {
            struct mutex *m = &mutexes[i];
            m->used = true;
            m->inherit = inherit;
            m->owner = NULL;
            list_init(&m->waiters);
            list_init(&m->held_node);
            return (int)i;
        }
    }
    return -1;
}

struct mutex *mutex_get(uint32_t id) {
    return (id < MAX_MUTEXES && mutexes[id].used) ? &mutexes[id] : NULL;
}

// A task's effective priority is the best (lowest number) of its own base
// priority and the priority of every task waiting for a mutex it holds.
static void recompute_priority(struct task *t) {
    uint8_t p = t->base_priority;
    struct list_node *pos;
    list_for_each(pos, &t->held_mutexes) {
        struct mutex *m = container_of(pos, struct mutex, held_node);
        if (m->inherit && !list_empty(&m->waiters)) {
            uint8_t w = container_of(m->waiters.next, struct task, node)->priority;
            if (w < p) {
                p = w;
            }
        }
    }
    sched_set_priority(t, p);
}

static void take_ownership(struct mutex *m, struct task *t) {
    m->owner = t;
    list_push_back(&t->held_mutexes, &m->held_node);
}

uint32_t mutex_lock(struct mutex *m) {
    struct task *self = current_task;
    if (m->owner == NULL) {
        take_ownership(m, self);
        return 0;
    }
    if (m->owner == self) {
        return E_DEADLK;          // locking twice would wait forever
    }

    self->blocked_on = m;
    sched_block(&m->waiters, WAIT_FOREVER);

    // Priority inheritance: the owner now holds up a more urgent task, so it
    // runs at that task's priority until it unlocks. If the owner is itself
    // blocked on another mutex, pass the boost down the chain.
    if (m->inherit) {
        struct task *owner = m->owner;
        for (uint32_t depth = 0; owner && depth < MAX_TASKS; depth++) {
            if (self->priority >= owner->priority) {
                break;            // already at least as urgent
            }
            sched_set_priority(owner, self->priority);
            owner = owner->blocked_on ? owner->blocked_on->owner : NULL;
        }
    }
    return 0;   // when we wake up, mutex_unlock() has made us the owner
}

// Release m on behalf of its owner `self`.
static uint32_t unlock_as(struct mutex *m, struct task *self) {
    if (m->owner != self) {
        return E_PERM;            // only the owner may unlock
    }
    list_remove(&m->held_node);

    // Hand the mutex directly to the most urgent waiter, if any.
    struct task *next = sched_wake_one(&m->waiters, 0);
    if (next) {
        next->blocked_on = NULL;
        take_ownership(m, next);
        recompute_priority(next); // it may inherit from remaining waiters
    } else {
        m->owner = NULL;
    }

    // Drop any priority we inherited through this mutex. If that makes us
    // less urgent than the task we just woke, we are preempted right away.
    recompute_priority(self);
    return 0;
}

uint32_t mutex_unlock(struct mutex *m) {
    return unlock_as(m, current_task);
}

uint32_t mutex_destroy(struct mutex *m) {
    if (m->owner || !list_empty(&m->waiters)) {
        return (uint32_t)E_AGAIN;    // still in use
    }
    m->used = false;
    return 0;
}

// A waiter gave up (it was killed): the owner may no longer deserve the
// priority it inherited from that waiter.
void sync_waiter_left(struct mutex *m) {
    if (m->owner) {
        recompute_priority(m->owner);
    }
}

// A dying task must not take its locks to the grave: unlock everything it
// holds, so the waiters can proceed.
void sync_release_all(struct task *t) {
    while (!list_empty(&t->held_mutexes)) {
        struct mutex *m = container_of(t->held_mutexes.next, struct mutex, held_node);
        unlock_as(m, t);
    }
}

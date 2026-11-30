// sched.c - Session 4: a preemptive round-robin scheduler.
//
// Runnable tasks sit in a circular linked list. Every TIME_SLICE_TICKS
// milliseconds the SysTick handler requests a context switch, and the next
// task in the circle gets the CPU. A task may also give up the rest of its
// slice early by calling sched_yield().
#include <stddef.h>

#include "arch/cm0.h"
#include "hal/clocks.h"
#include "kernel/sched.h"

struct task *current_task;

static volatile uint32_t ticks;
static uint32_t slice_left = TIME_SLICE_TICKS;

__attribute__((noreturn)) void start_first_task(uint32_t *sp);   // switch.S

static inline void request_switch(void) {
    MMIO32(SCB_ICSR) = SCB_ICSR_PENDSVSET;   // PendSV runs when nothing more urgent is
}

// Insert t into the circle, just after current_task. Interrupts must be off.
void sched_add(struct task *t) {
    t->state = TASK_READY;
    if (!current_task) {
        t->next = t;              // first task: a circle of one
        current_task = t;
    } else {
        t->next = current_task->next;
        current_task->next = t;
    }
}

// Remove a dead task from the circle and free its table slot.
static void reap(struct task *dead) {
    struct task *p = dead;
    while (p->next != dead) {
        p = p->next;              // find the predecessor
    }
    p->next = dead->next;
    dead->state = TASK_UNUSED;
}

// Called by pendsv_handler, with interrupts disabled, after the outgoing
// task's registers have been saved. Returns the task to run next.
struct task *sched_switch(void) {
    struct task *prev = current_task;
    struct task *next = prev->next;

    if (prev->state == TASK_RUNNING) {
        prev->state = TASK_READY;
    }
    while (next->state != TASK_READY) {
        next = next->next;
    }
    if (prev->state == TASK_DEAD) {
        // Safe now: we are on the main stack, nothing uses prev's stack.
        reap(prev);
    }

    next->state = TASK_RUNNING;
    current_task = next;
    slice_left = TIME_SLICE_TICKS;
    return next;
}

// SysTick: the heartbeat of the kernel. Overrides the weak default handler.
void systick_handler(void) {
    ticks++;
    if (--slice_left == 0) {
        request_switch();         // time's up for the current task
    }
}

void sched_yield(void) {
    request_switch();             // PendSV fires as soon as we return to thread mode
}

void sched_exit_current(void) {
    irq_disable();
    current_task->state = TASK_DEAD;
    request_switch();
    irq_enable();                 // PendSV is taken here and never comes back
    for (;;) {
    }
}

uint32_t sched_ticks(void) {
    return ticks;
}

// The idle task runs when nobody else wants the CPU. WFI halts the core
// until the next interrupt, saving power.
static void idle_task(void *arg) {
    (void)arg;
    for (;;) {
        wfi();
    }
}

void sched_start(void) {
    task_create("idle", idle_task, NULL);

    irq_disable();
    // SysTick and SVC share a priority level; PendSV is the lowest of all so
    // a context switch never interrupts another handler.
    set_system_priorities(PRIO_LOW, PRIO_LOWEST, PRIO_LOW);
    systick_start(CLK_SYS_HZ / TICK_HZ);

    current_task->state = TASK_RUNNING;
    start_first_task(current_task->sp);   // never returns
}

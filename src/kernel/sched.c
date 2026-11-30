// sched.c - Session 5: a preemptive, fixed-priority real-time scheduler.
//
// Rule: the CPU always runs the highest-priority task that is ready.
// Tasks of equal priority take turns (round-robin, TIME_SLICE_TICKS each).
//
// Data structures:
//   ready[p]      one FIFO queue of READY tasks per priority level p
//   ready_bitmap  bit p set  <=>  ready[p] is non-empty
//   sleep_list    SLEEPING tasks, sorted by wake_tick (soonest first)
//   current_task  the RUNNING task; it is in no queue while it runs
//
// Every operation is bounded by a constant (NUM_PRIORITIES, MAX_TASKS)
// rather than depending on how busy the system is. That bound is what makes
// the scheduler's own timing predictable, which is the "real-time" part.
#include <stddef.h>

#include "arch/cm0.h"
#include "hal/clocks.h"
#include "kernel/sched.h"

struct task *current_task;

static struct list_node ready[NUM_PRIORITIES];
static uint32_t ready_bitmap;
static struct list_node sleep_list;

static volatile uint32_t ticks;
static uint32_t slice_left = TIME_SLICE_TICKS;
static uint32_t idle_ticks;

__attribute__((noreturn)) void sched_launch(uint32_t *boot_psp);   // switch.S

static inline void request_switch(void) {
    MMIO32(SCB_ICSR) = SCB_ICSR_PENDSVSET;   // PendSV runs when nothing more urgent is
}

// "Has time a reached time b?" Correct even when the tick counter wraps
// around 2^32: the difference is interpreted as a signed distance.
static inline bool time_reached(uint32_t a, uint32_t b) {
    return (int32_t)(a - b) >= 0;
}

// ---------------------------------------------------------------- ready queues
// All of these must be called with interrupts disabled.

static void make_ready(struct task *t) {
    t->state = TASK_READY;
    list_push_back(&ready[t->priority], &t->node);
    ready_bitmap |= 1u << t->priority;
}

// Index of the most urgent non-empty ready queue. The M0+ has no "count
// leading zeros" instruction, so we scan; at most NUM_PRIORITIES steps.
static uint32_t highest_ready_priority(void) {
    for (uint32_t p = 0; p < NUM_PRIORITIES; p++) {
        if (ready_bitmap & (1u << p)) {
            return p;
        }
    }
    return PRIO_IDLE;   // unreachable: the idle task is always ready
}

static struct task *pop_highest(void) {
    uint32_t p = highest_ready_priority();
    struct list_node *n = list_pop_front(&ready[p]);
    if (list_empty(&ready[p])) {
        ready_bitmap &= ~(1u << p);
    }
    return container_of(n, struct task, node);
}

// Make t ready, and preempt the current task if t is more urgent.
static void wake(struct task *t) {
    make_ready(t);
    if (current_task && t->priority < current_task->priority) {
        request_switch();
    }
}

void sched_add(struct task *t) {
    uint32_t s = irq_save();
    wake(t);
    irq_restore(s);
}

// ---------------------------------------------------------------- switching

// Remove a dead task from the system and free its table slot.
static void reap(struct task *dead) {
    list_remove(&dead->node);
    dead->state = TASK_UNUSED;
}

// Called by pendsv_handler, with interrupts disabled, after the outgoing
// task's registers have been saved. Returns the task to run next.
struct task *sched_switch(void) {
    struct task *prev = current_task;

    if (prev->state == TASK_RUNNING) {
        make_ready(prev);          // preempted or yielded: back of its queue
    } else if (prev->state == TASK_DEAD) {
        reap(prev);                // safe: we are on the main stack now
    }
    // (A SLEEPING task is already in the sleep list.)

    struct task *next = pop_highest();
    next->state = TASK_RUNNING;
    current_task = next;
    slice_left = TIME_SLICE_TICKS;

    // Privilege is per task: CONTROL.nPRIV (bit 0) = 1 makes thread mode
    // unprivileged. We are in handler mode (always privileged), so this only
    // takes effect when the exception returns into the new task.
    uint32_t control = next->privileged ? 0u : 1u;
    __asm volatile("msr control, %0" :: "r"(control) : "memory");
    return next;
}

// ---------------------------------------------------------------- the tick

void systick_handler(void) {
    ticks++;

    // Statistics: charge this tick to whoever was running.
    current_task->run_ticks++;
    if (current_task->priority == PRIO_IDLE) {
        idle_ticks++;
    }

    // Wake every sleeper whose time has come. The list is sorted, so we only
    // ever look at its head.
    while (!list_empty(&sleep_list)) {
        struct task *t = container_of(sleep_list.next, struct task, node);
        if (!time_reached(ticks, t->wake_tick)) {
            break;
        }
        list_remove(&t->node);
        wake(t);
    }

    // Time slicing: only matters if another task of the same priority is
    // waiting. Otherwise the current task simply keeps the CPU.
    if (--slice_left == 0) {
        slice_left = TIME_SLICE_TICKS;
        if (!list_empty(&ready[current_task->priority])) {
            request_switch();
        }
    }
}

// ---------------------------------------------------------------- task API

void sched_yield(void) {
    request_switch();
}

void sched_sleep(uint32_t ms) {
    if (ms == 0) {
        sched_yield();
        return;
    }
    uint32_t s = irq_save();
    struct task *t = current_task;
    t->wake_tick = ticks + ms;
    t->state = TASK_SLEEPING;

    // Keep the sleep list sorted: insert before the first later sleeper.
    struct list_node *pos;
    list_for_each(pos, &sleep_list) {
        struct task *other = container_of(pos, struct task, node);
        if (!time_reached(t->wake_tick, other->wake_tick)) {
            break;
        }
    }
    list_insert_before(pos, &t->node);

    request_switch();
    irq_restore(s);   // PendSV is taken right here; we resume after waking
}

bool sched_sleep_until(uint32_t *last_wake, uint32_t period) {
    *last_wake += period;
    uint32_t now = ticks;
    if (time_reached(now, *last_wake)) {
        return false;             // already late: deadline missed, don't sleep
    }
    sched_sleep(*last_wake - now);
    return true;
}

// Mark the running task dead. Called from handler mode (a system call or the
// fault handler): the switch happens when that handler returns, and the dead
// task is reaped by sched_switch() once we are off its stack.
void sched_kill_current(void) {
    uint32_t s = irq_save();
    current_task->state = TASK_DEAD;
    request_switch();
    irq_restore(s);
}

uint32_t sched_ticks(void) {
    return ticks;
}

uint32_t sched_idle_ticks(void) {
    return idle_ticks;
}

// ---------------------------------------------------------------- startup

// The idle task runs when nobody else wants the CPU. WFI halts the core
// until the next interrupt, saving power.
static void idle_task(void *arg) {
    (void)arg;
    for (;;) {
        wfi();
    }
}

void sched_init(void) {
    for (uint32_t p = 0; p < NUM_PRIORITIES; p++) {
        list_init(&ready[p]);
    }
    list_init(&sleep_list);
}

// A stand-in "task" for the boot code, so that the very first context
// switch can go through the normal PendSV path: PendSV saves the boot code's
// registers onto boot_stack (never to be resumed) and reaps it as dead.
static struct task boot_task = {.state = TASK_DEAD, .privileged = 1};
static uint32_t boot_stack[32] __attribute__((aligned(8)));

void sched_start(void) {
    task_create("idle", idle_task, NULL, PRIO_IDLE, TASK_PRIVILEGED);

    irq_disable();
    // SysTick and SVC share a priority level; PendSV is the lowest of all so
    // a context switch never interrupts another handler.
    set_system_priorities(PRIO_LOW, PRIO_LOWEST, PRIO_LOW);
    systick_start(CLK_SYS_HZ / TICK_HZ);

    list_init(&boot_task.node);
    current_task = &boot_task;
    sched_launch(boot_stack + 32);   // never returns
}

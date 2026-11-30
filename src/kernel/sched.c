// sched.c - a preemptive, fixed-priority real-time scheduler.
//
// Rule: the CPU always runs the highest-priority task that is ready.
// Tasks of equal priority take turns (round-robin, TIME_SLICE_TICKS each).
//
// Data structures:
//   ready[p]      one FIFO queue of READY tasks per priority level p
//   ready_bitmap  bit p set  <=>  ready[p] is non-empty
//   sleep_list    tasks with a wake-up time (sleeping, or blocked with a
//                 timeout), sorted soonest first, linked through sleep_node
//   wait queues   owned by semaphores/mutexes (sync.c); BLOCKED tasks sit
//                 in one, sorted by priority, linked through node
//   current_task  the RUNNING task; it is in no queue while it runs
//
// Every operation is bounded by a constant (NUM_PRIORITIES, MAX_TASKS)
// rather than depending on how busy the system is. That bound is what makes
// the scheduler's own timing predictable, which is the "real-time" part.
#include <stddef.h>

#include "arch/cm0.h"
#include "hal/clocks.h"
#include "kernel/sched.h"
#include "kernel/mpu.h"
#include "kernel/sync.h"
#include "lib/kprintf.h"
#include "vm/vm.h"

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
// All of these must be called with interrupts disabled (or from a handler at
// kernel priority, which amounts to the same thing).

static void make_ready(struct task *t) {
    t->state = TASK_READY;
    list_push_back(&ready[t->priority], &t->node);
    ready_bitmap |= 1u << t->priority;
}

static void unready(struct task *t) {
    list_remove(&t->node);
    if (list_empty(&ready[t->priority])) {
        ready_bitmap &= ~(1u << t->priority);
    }
}

// Index of the most urgent non-empty ready queue. The M0+ has no "count
// leading zeros" instruction, so we scan; at most NUM_PRIORITIES steps.
static uint32_t highest_ready_priority(void) {
    for (uint32_t p = 0; p < NUM_PRIORITIES; p++) {
        if (ready_bitmap & (1u << p)) {
            return p;
        }
    }
    return NUM_PRIORITIES;   // nothing ready
}

static struct task *pop_highest(void) {
    uint32_t p = highest_ready_priority();
    struct task *t = container_of(ready[p].next, struct task, node);
    unready(t);
    return t;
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

// ---------------------------------------------------------------- sleep list

static void sleep_list_insert(struct task *t, uint32_t wake_tick) {
    t->wake_tick = wake_tick;
    struct list_node *pos;
    list_for_each(pos, &sleep_list) {
        struct task *other = container_of(pos, struct task, sleep_node);
        if (!time_reached(wake_tick, other->wake_tick)) {
            break;                 // insert before the first later sleeper
        }
    }
    list_insert_before(pos, &t->sleep_node);
}

// ---------------------------------------------------------------- blocking

// Insert t into a wait queue, keeping it sorted by priority (FIFO among
// equals), so that the most urgent waiter is always at the front.
static void wait_queue_insert(struct list_node *queue, struct task *t) {
    struct list_node *pos;
    list_for_each(pos, queue) {
        if (container_of(pos, struct task, node)->priority > t->priority) {
            break;
        }
    }
    list_insert_before(pos, &t->node);
    t->wait_queue = queue;
}

void sched_block(struct list_node *queue, uint32_t timeout_ms) {
    struct task *t = current_task;
    t->state = TASK_BLOCKED;
    wait_queue_insert(queue, t);
    if (timeout_ms != WAIT_FOREVER) {
        sleep_list_insert(t, ticks + timeout_ms);
    }
    request_switch();
}

// Take a blocked task out of its wait queue (and the sleep list, if it had
// a timeout), deliver `result` as the return value of the system call it is
// blocked in, and make it ready.
static void unblock(struct task *t, uint32_t result) {
    list_remove(&t->node);
    list_remove(&t->sleep_node);
    t->wait_queue = NULL;
    if (t->svc_frame) {
        t->svc_frame[0] = result;   // becomes r0 when the task resumes
    }
    wake(t);
}

struct task *sched_wake_one(struct list_node *queue, uint32_t result) {
    if (list_empty(queue)) {
        return NULL;
    }
    struct task *t = container_of(queue->next, struct task, node);
    unblock(t, result);
    return t;
}

void sched_wake_all(struct list_node *queue, uint32_t result) {
    while (sched_wake_one(queue, result)) {
    }
}

// Change a task's effective priority, wherever it currently is.
void sched_set_priority(struct task *t, uint8_t prio) {
    if (t->priority == prio) {
        return;
    }
    switch (t->state) {
    case TASK_READY:
        unready(t);
        t->priority = prio;
        wake(t);                     // re-queue at the new level
        break;
    case TASK_BLOCKED: {
        struct list_node *q = t->wait_queue;
        list_remove(&t->node);
        t->priority = prio;
        wait_queue_insert(q, t);     // re-sort within its wait queue
        break;
    }
    case TASK_RUNNING:
        t->priority = prio;
        if (highest_ready_priority() < prio) {
            request_switch();        // lowered below someone who is waiting
        }
        break;
    default:
        t->priority = prio;
        break;
    }
}

// ---------------------------------------------------------------- switching

// Remove a dead task from the system and free its table slot.
static void reap(struct task *dead) {
    list_remove(&dead->node);
    list_remove(&dead->sleep_node);
    dead->state = TASK_UNUSED;
}

// Called by pendsv_handler, with interrupts disabled, after the outgoing
// task's registers have been saved. Returns the task to run next.
struct task *sched_switch(void) {
    struct task *prev = current_task;

    // Stack overflow check: did the outgoing task write into its red zone?
    if (prev->id < MAX_TASKS && prev->state != TASK_DEAD && task_stack_overflowed(prev)) {
        kprintf("\n*** STACK OVERFLOW in task %u '%s' (used %lu of %u bytes)\n",
                prev->id, prev->name, task_stack_used(prev), STACK_SIZE);
        kprintf("Task killed; the rest of the system keeps running.\n");
        sync_release_all(prev);
        vm_release(prev);
        if (prev->blocked_on) {
            struct mutex *m = prev->blocked_on;
            prev->blocked_on = NULL;
            list_remove(&prev->node);
            sync_waiter_left(m);
        }
        prev->state = TASK_DEAD;      // reaped just below
    }

    if (prev->state == TASK_RUNNING) {
        make_ready(prev);          // preempted or yielded: back of its queue
    } else if (prev->state == TASK_DEAD) {
        reap(prev);                // safe: we are on the main stack now
    }
    // (SLEEPING and BLOCKED tasks are already in their lists.)

    struct task *next = pop_highest();
    next->state = TASK_RUNNING;
    current_task = next;
    slice_left = TIME_SLICE_TICKS;

    // Privilege is per task: CONTROL.nPRIV (bit 0) = 1 makes thread mode
    // unprivileged. We are in handler mode (always privileged), so this only
    // takes effect when the exception returns into the new task.
    uint32_t control = next->privileged ? 0u : 1u;
    __asm volatile("msr control, %0" :: "r"(control) : "memory");

    // Memory protection: the new task may touch its own stack, no other.
    mpu_switch_to(next);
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

    // Wake every task whose time has come. The list is sorted, so we only
    // ever look at its head.
    while (!list_empty(&sleep_list)) {
        struct task *t = container_of(sleep_list.next, struct task, sleep_node);
        if (!time_reached(ticks, t->wake_tick)) {
            break;
        }
        list_remove(&t->sleep_node);
        if (t->state == TASK_BLOCKED) {
            unblock(t, (uint32_t)E_TIMEDOUT);   // waited too long
        } else {
            wake(t);
        }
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
    current_task->state = TASK_SLEEPING;
    sleep_list_insert(current_task, ticks + ms);
    request_switch();
    irq_restore(s);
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
    sync_release_all(current_task);   // don't leave mutexes locked forever
    vm_release(current_task);         // return its page frames
    current_task->state = TASK_DEAD;
    request_switch();
    irq_restore(s);
}

// Kill any task. The running task is handled by sched_kill_current(); any
// other task is not using its stack, so we can unlink it and free its slot
// at once.
void sched_kill(struct task *t) {
    if (t == current_task) {
        sched_kill_current();
        return;
    }
    uint32_t s = irq_save();
    sync_release_all(t);
    vm_release(t);
    struct mutex *waiting_for = t->blocked_on;
    if (t->state == TASK_READY) {
        unready(t);
    } else {
        list_remove(&t->node);         // wait queue (if any)
    }
    list_remove(&t->sleep_node);       // sleep list (if any)
    t->wait_queue = NULL;
    t->blocked_on = NULL;
    t->state = TASK_UNUSED;
    if (waiting_for) {
        sync_waiter_left(waiting_for); // may lower the owner's boosted priority
    }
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
    // SysTick, SVC and device interrupts share one priority level, so kernel
    // code never interrupts kernel code. PendSV is the lowest of all so a
    // context switch never interrupts another handler.
    set_system_priorities(PRIO_LOW, PRIO_LOWEST, PRIO_LOW);
    systick_start(CLK_SYS_HZ / TICK_HZ);

    list_init(&boot_task.node);
    list_init(&boot_task.sleep_node);
    list_init(&boot_task.held_mutexes);
    current_task = &boot_task;
    sched_launch(boot_stack + 32);   // never returns
}

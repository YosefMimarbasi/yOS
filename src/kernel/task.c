// task.c - creating tasks.
//
// A task is (1) a stack and (2) a TCB holding that stack's saved pointer.
// To create one we build, by hand, a stack that looks exactly as if the task
// had been running and was interrupted. The first context switch to it then
// "returns" into the entry function as if resuming it.
//
// Layout of a fresh task's stack (addresses grow upward):
//
//   sp ->  r4  r5  r6  r7  r8  r9  r10 r11     saved by our PendSV code
//          r0  r1  r2  r3  r12 lr  pc  xpsr    saved by the hardware on
//                                              exception entry
//          (top of stack)
//
// r0 = arg (first C argument), pc = entry (bit 0 cleared), lr =
// task_exit_trampoline (so returning from entry exits the task),
// xpsr = 0x01000000 (Thumb bit).
#include <stddef.h>

#include "arch/cm0.h"
#include "kernel/sched.h"
#include "kernel/task.h"
#include "lib/string.h"
#include "user/syscall.h"

struct task task_table[MAX_TASKS];

// One stack per task slot. Each is aligned to its own size so that a single
// MPU region can cover exactly one stack (session 11); that also satisfies
// the 8-byte alignment the ARM calling convention requires.
static uint32_t task_stacks[MAX_TASKS][STACK_SIZE / 4] __attribute__((aligned(STACK_SIZE)));

uint32_t *task_stacks_base(void) {
    return &task_stacks[0][0];
}

#define XPSR_THUMB (1u << 24)

// Every new stack is "painted" with this pattern. Later, the first word
// (counting up from the bottom) that no longer holds it shows how deep the
// stack has ever grown: its high-water mark.
#define STACK_PAINT 0xdeadbeefu

uint32_t task_stack_used(const struct task *t) {
    uint32_t words = STACK_SIZE / 4, i = 0;
    while (i < words && t->stack_base[i] == STACK_PAINT) {
        i++;
    }
    return (words - i) * 4;
}

// The bottom STACK_RED_ZONE bytes of every stack should never be used. If
// any of them has lost its paint, the task has (nearly) overflowed: stop it
// before it scribbles over the stack below. The scheduler checks this on
// every context switch.
bool task_stack_overflowed(const struct task *t) {
    for (uint32_t i = 0; i < STACK_RED_ZONE / 4; i++) {
        if (t->stack_base[i] != STACK_PAINT) {
            return true;
        }
    }
    return false;
}

// A task's entry function "returns" here. It runs in the task's own (possibly
// unprivileged) mode, so it must exit through a system call.
static void task_exit_trampoline(void) {
    sys_exit();
}

struct task *task_create(const char *name, task_entry_t entry, void *arg,
                         uint8_t priority, uint32_t flags) {
    uint32_t saved = irq_save();   // the task table is shared with the scheduler

    struct task *t = NULL;
    for (uint32_t i = 0; i < MAX_TASKS; i++) {
        if (task_table[i].state == TASK_UNUSED) {
            t = &task_table[i];
            t->id = (uint8_t)i;
            t->stack_base = task_stacks[i];
            break;
        }
    }
    if (!t) {
        irq_restore(saved);
        return NULL;
    }

    strncpy_safe(t->name, name, sizeof t->name);
    t->priority = priority < NUM_PRIORITIES ? priority : PRIO_IDLE;
    t->base_priority = t->priority;
    t->privileged = (flags & TASK_PRIVILEGED) ? 1 : 0;
    t->run_ticks = 0;
    t->wait_queue = NULL;
    t->blocked_on = NULL;
    t->svc_frame = NULL;
    list_init(&t->node);
    list_init(&t->sleep_node);
    list_init(&t->held_mutexes);

    for (uint32_t i = 0; i < STACK_SIZE / 4; i++) {
        t->stack_base[i] = STACK_PAINT;
    }

    uint32_t *sp = t->stack_base + STACK_SIZE / 4;   // one past the top
    *--sp = XPSR_THUMB;                // xpsr
    // pc: where the task starts. A C function pointer has bit 0 set (it
    // marks Thumb code), but an exception frame must hold the real address
    // of the instruction, with bit 0 clear. Real hardware misbehaves if it
    // isn't (the emulator happens not to care).
    *--sp = (uint32_t)entry & ~1u;
    *--sp = (uint32_t)task_exit_trampoline;  // lr: where entry() returns to
    *--sp = 0;                         // r12
    *--sp = 0;                         // r3
    *--sp = 0;                         // r2
    *--sp = 0;                         // r1
    *--sp = (uint32_t)arg;             // r0: the argument
    for (int r = 11; r >= 4; r--) {
        *--sp = 0;                     // r11 .. r4
    }
    t->sp = sp;

    sched_add(t);
    irq_restore(saved);
    return t;
}

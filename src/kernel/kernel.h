// kernel.h - kernel-wide configuration.
#ifndef KERNEL_KERNEL_H
#define KERNEL_KERNEL_H

#define TICK_HZ          1000u   // SysTick rate: one tick = 1 ms
#define MAX_TASKS        12u     // size of the static task table
#define STACK_SIZE       2048u   // bytes per task stack (power of two for the MPU)
#define STACK_RED_ZONE   128u    // bottom bytes that must stay unused
#define TIME_SLICE_TICKS 10u     // round-robin quantum among equal priorities: 10 ms

// Priorities: 0 is the most urgent. The idle task alone uses the lowest.
#define NUM_PRIORITIES   8u
#define PRIO_IDLE        (NUM_PRIORITIES - 1u)

#define MAX_SEMAPHORES   16u
#define MAX_MUTEXES      8u
#define WAIT_FOREVER     0u      // timeout value meaning "no timeout"

#endif

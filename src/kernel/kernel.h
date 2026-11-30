// kernel.h - kernel-wide configuration.
#ifndef KERNEL_KERNEL_H
#define KERNEL_KERNEL_H

#define TICK_HZ          1000u   // SysTick rate: one tick = 1 ms
#define MAX_TASKS        8u      // size of the static task table
#define STACK_SIZE       1024u   // bytes per task stack (power of two: see session 11)
#define TIME_SLICE_TICKS 10u     // round-robin quantum: 10 ms

#endif

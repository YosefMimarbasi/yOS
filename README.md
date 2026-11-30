# yOS

A small operating system for the Raspberry Pi Pico (RP2040, ARM Cortex-M0+), written from scratch in C.

## Goals

- Preemptive real-time scheduler (fixed-priority, SysTick + PendSV context switching)
- Software-managed virtual memory (software page tables, demand paging, page replacement)
- Interactive UART shell

Status: Phase 0 (bare-metal bring-up).

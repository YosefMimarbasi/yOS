// switch.S - the context switch. This is the heart of the OS.
//
// A context switch saves every register of the running task onto its own
// stack, records that stack pointer in its TCB, picks another task, loads
// that task's stack pointer, and restores its registers. When the exception
// returns, the CPU is running the other task, which never notices that it
// was paused.
//
// Two stack pointers make this tidy on Cortex-M:
//   MSP (main stack)    - used by exception handlers and the kernel
//   PSP (process stack) - used by tasks; each task's PSP points into its own stack
//
// On exception entry the hardware pushes r0-r3, r12, lr, pc, xpsr onto the
// PSP automatically. We only have to save the other eight (r4-r11).

    .syntax unified
    .cpu cortex-m0plus
    .thumb

    .section .text.pendsv_handler, "ax"
    .global pendsv_handler
    .type pendsv_handler, %function
    .thumb_func
// PendSV runs at the lowest exception priority, so it only starts once every
// other interrupt handler has finished; we never switch tasks in the middle
// of an ISR. The scheduler requests it by setting ICSR.PENDSVSET.
pendsv_handler:
    // ---- save the outgoing task -------------------------------------------
    mrs   r0, psp              // r0 = task's stack, just below the hw frame
    subs  r0, #32              // make room for r4-r11 (8 words)
    stmia r0!, {r4-r7}         // M0+ STM can only store r0-r7 ...
    mov   r4, r8               // ... so copy r8-r11 down into r4-r7 first
    mov   r5, r9
    mov   r6, r10
    mov   r7, r11
    stmia r0!, {r4-r7}
    subs  r0, #32              // r0 = start of the saved block
    ldr   r1, =current_task
    ldr   r1, [r1]             // r1 = current_task
    str   r0, [r1]             // current_task->sp = r0

    // ---- choose the next task (C code) ---------------------------------------
    mov   r4, lr               // keep EXC_RETURN safe across the call (r4 is
                               // callee-saved, and already stashed above)
    cpsid i                    // the scheduler's lists must not change under us
    bl    sched_switch         // r0 = next task (also stored in current_task)
    cpsie i
    mov   lr, r4

    // ---- restore the incoming task ------------------------------------------
    ldr   r0, [r0]             // r0 = next->sp
    adds  r0, #16
    ldmia r0!, {r4-r7}         // load saved r8-r11 into r4-r7 ...
    mov   r8, r4
    mov   r9, r5
    mov   r10, r6
    mov   r11, r7
    msr   psp, r0              // r0 now points at the hardware frame
    subs  r0, #32
    ldmia r0!, {r4-r7}         // finally the real r4-r7
    bx    lr                   // exception return: hardware pops r0-r3, r12,
                               // lr, pc, xpsr from the new PSP -> new task runs

    .section .text.sched_launch, "ax"
    .global sched_launch
    .type sched_launch, %function
    .thumb_func
// void sched_launch(uint32_t *boot_psp)
// Start multitasking by making the boot code look like a task and asking
// for a context switch. From then on, every switch goes through PendSV.
sched_launch:
    msr   psp, r0              // a small throwaway stack for the boot code
    movs  r0, #2
    msr   control, r0          // CONTROL.SPSEL = 1: thread mode uses PSP
    isb                        // required after writing CONTROL
    ldr   r0, =__stack_top
    msr   msp, r0              // reset MSP: main()'s old frames are abandoned
                               // and the whole boot stack becomes the
                               // exception (kernel) stack
    ldr   r0, =0xe000ed04      // SCB_ICSR
    ldr   r1, =0x10000000      // PENDSVSET
    str   r1, [r0]
    cpsie i                    // PendSV is taken immediately. It saves these
1:  b     1b                   // registers onto the boot stack and switches to
                               // the highest-priority task. We never get here
                               // again.

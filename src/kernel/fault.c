// fault.c - what happens when the CPU hits an error.
//
// The Cortex-M0+ has a single fault exception, HardFault. It is raised for
// undefined instructions, bus errors (reading memory that does not exist),
// unaligned accesses, executing from a non-executable address, MPU
// violations, and calling SVC with interrupts masked.
//
// On exception entry the hardware has already pushed 8 registers (the
// "exception frame") onto whichever stack was in use:
//
//     frame[0] r0   frame[1] r1   frame[2] r2   frame[3] r3
//     frame[4] r12  frame[5] lr   frame[6] pc   frame[7] xpsr
//
// frame[6] is the address of the instruction that faulted: the single most
// useful number when debugging a crash.
#include <stdint.h>

#include "arch/cm0.h"
#include "lib/kprintf.h"

void hardfault_report(uint32_t *frame, uint32_t exc_return);

// The entry point must be written in assembly: we need to know which stack
// the frame was pushed onto before C code touches any stack. Bit 2 of the
// EXC_RETURN value in LR tells us: 0 = main stack (MSP), 1 = process stack (PSP).
__attribute__((naked)) void hardfault_handler(void) {
    __asm volatile(
        "movs r0, #4            \n"
        "mov  r1, lr            \n"
        "tst  r0, r1            \n"   // test EXC_RETURN bit 2
        "beq  1f                \n"
        "mrs  r0, psp           \n"   // r0 = frame on the process stack
        "b    2f                \n"
        "1:                     \n"
        "mrs  r0, msp           \n"   // r0 = frame on the main stack
        "2:                     \n"
        "push {r1}              \n"   // keep EXC_RETURN
        "bl   hardfault_report  \n"   // hardfault_report(frame, exc_return)
        "pop  {r0}              \n"
        "bx   r0                \n");  // exception return (if it ever returns)
}

void hardfault_report(uint32_t *frame, uint32_t exc_return) {
    kprintf("\n*** HARD FAULT ***\n");
    kprintf("  pc  = 0x%08lx   <- faulting instruction\n", frame[6]);
    kprintf("  lr  = 0x%08lx   xpsr = 0x%08lx\n", frame[5], frame[7]);
    kprintf("  r0  = 0x%08lx   r1   = 0x%08lx\n", frame[0], frame[1]);
    kprintf("  r2  = 0x%08lx   r3   = 0x%08lx\n", frame[2], frame[3]);
    kprintf("  r12 = 0x%08lx   stack = %s\n", frame[4], (exc_return & 4) ? "PSP" : "MSP");
    kprintf("System halted. Look up the pc with:\n");
    kprintf("  arm-none-eabi-addr2line -e build/yos.elf 0x%08lx\n", frame[6]);
    irq_disable();
    for (;;) {
        wfi();
    }
}

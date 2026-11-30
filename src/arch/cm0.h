// cm0.h - the ARM Cortex-M0+ core: its system registers and special
// instructions.
//
// Everything in rp2040.h was designed by Raspberry Pi. Everything here was
// designed by ARM and is identical on every Cortex-M0+ chip (ARMv6-M
// Architecture Reference Manual; RP2040 datasheet section 2.4).
#ifndef ARCH_CM0_H
#define ARCH_CM0_H

#include <stdint.h>

#include "hal/rp2040.h"   // for MMIO32

// ---------------------------------------------------------------------------
// System Control Space (0xE000E000): SysTick, NVIC and SCB.
// ---------------------------------------------------------------------------
#define SYST_CSR        0xe000e010u   // SysTick control and status
#define SYST_RVR        0xe000e014u   // reload value (24 bits)
#define SYST_CVR        0xe000e018u   // current value
#define SYST_CSR_ENABLE    (1u << 0)
#define SYST_CSR_TICKINT   (1u << 1)  // raise the SysTick exception at 0
#define SYST_CSR_CLKSOURCE (1u << 2)  // count the processor clock

#define NVIC_ISER       0xe000e100u   // write 1 = enable IRQ
#define NVIC_ICER       0xe000e180u   // write 1 = disable IRQ
#define NVIC_ICPR       0xe000e280u   // write 1 = clear pending IRQ
#define NVIC_IPR(n)     (0xe000e400u + 4u * (n))   // priorities, 4 IRQs per word

#define SCB_ICSR        0xe000ed04u   // interrupt control and state
#define SCB_VTOR        0xe000ed08u
#define SCB_AIRCR       0xe000ed0cu   // includes the system reset request
#define SCB_SHPR2       0xe000ed1cu   // SVCall priority (bits 31:30)
#define SCB_SHPR3       0xe000ed20u   // SysTick (31:30) and PendSV (23:22)
#define SCB_ICSR_PENDSVSET (1u << 28)

// The M0+ implements only the top 2 bits of each 8-bit priority field, giving
// four levels. Lower number = more urgent.
#define PRIO_HIGHEST 0x00u
#define PRIO_HIGH    0x40u
#define PRIO_LOW     0x80u
#define PRIO_LOWEST  0xc0u

// RP2040 interrupt numbers (datasheet 2.3.2)
#define IRQ_TIMER0  0
#define IRQ_UART0   20

// ---------------------------------------------------------------------------
// Special instructions. C has no way to express these, so we use inline
// assembly. The "memory" clobber is a compiler barrier: it stops the compiler
// from moving memory accesses across the instruction.
// ---------------------------------------------------------------------------
static inline void irq_disable(void) { __asm volatile("cpsid i" ::: "memory"); }
static inline void irq_enable(void)  { __asm volatile("cpsie i" ::: "memory"); }
static inline void wfi(void)         { __asm volatile("wfi" ::: "memory"); }
static inline void isb(void)         { __asm volatile("isb" ::: "memory"); }
static inline void dsb(void)         { __asm volatile("dsb" ::: "memory"); }

// PRIMASK = 1 means "all configurable-priority interrupts are masked".
// irq_save()/irq_restore() nest correctly: the inner pair restores the
// outer state instead of blindly re-enabling interrupts.
static inline uint32_t irq_save(void) {
    uint32_t primask;
    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(primask) :: "memory");
    return primask;
}
static inline void irq_restore(uint32_t primask) {
    __asm volatile("msr primask, %0" :: "r"(primask) : "memory");
}

// ---------------------------------------------------------------------------
// SysTick: a 24-bit down-counter built into the core. It counts the CPU
// clock from RVR down to 0, raises the SysTick exception, and reloads.
// ---------------------------------------------------------------------------
static inline void systick_start(uint32_t cycles_per_tick) {
    MMIO32(SYST_RVR) = cycles_per_tick - 1;   // N-1: counting includes the 0
    MMIO32(SYST_CVR) = 0;                     // any write clears the counter
    MMIO32(SYST_CSR) = SYST_CSR_CLKSOURCE | SYST_CSR_TICKINT | SYST_CSR_ENABLE;
}

// Set the priority of the SysTick, PendSV and SVCall system exceptions.
static inline void set_system_priorities(uint32_t systick, uint32_t pendsv, uint32_t svcall) {
    MMIO32(SCB_SHPR3) = (systick << 24) | (pendsv << 16);
    MMIO32(SCB_SHPR2) = svcall << 24;
}

// ---------------------------------------------------------------------------
// NVIC helpers
// ---------------------------------------------------------------------------
static inline void nvic_enable(uint32_t irq) {
    MMIO32(NVIC_ICPR) = 1u << irq;   // discard any stale pending request
    MMIO32(NVIC_ISER) = 1u << irq;
}

static inline void nvic_disable(uint32_t irq) {
    MMIO32(NVIC_ICER) = 1u << irq;
}

// ARMv6-M only allows 32-bit accesses to the priority registers, so we
// read-modify-write the byte that belongs to this IRQ.
static inline void nvic_set_priority(uint32_t irq, uint32_t prio) {
    uint32_t shift = 8u * (irq % 4u);
    uint32_t v = MMIO32(NVIC_IPR(irq / 4u));
    v = (v & ~(0xffu << shift)) | ((prio & 0xffu) << shift);
    MMIO32(NVIC_IPR(irq / 4u)) = v;
}

#endif

// rp2040.h - addresses of the RP2040 hardware registers we use.
//
// Every peripheral is controlled through "memory-mapped registers": special
// addresses where a load or store talks to hardware instead of RAM. The
// numbers here come straight from the RP2040 datasheet; the section numbers
// in the comments tell you where to look them up.
#ifndef HAL_RP2040_H
#define HAL_RP2040_H

#include <stdint.h>

// Read or write a 32-bit hardware register. "volatile" tells the compiler that
// every access matters and must really happen, in order: it may not cache the
// value in a CPU register or skip a write that looks redundant.
#define MMIO32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

// Atomic register aliases (datasheet 2.1.2). Every peripheral register can
// also be reached at +0x1000 (XOR bits), +0x2000 (SET bits), +0x3000 (CLEAR
// bits). Writing a mask there changes only those bits, in a single store, so
// no read-modify-write is needed (and nothing can interrupt one halfway).
#define REG_ALIAS_XOR 0x1000u
#define REG_ALIAS_SET 0x2000u
#define REG_ALIAS_CLR 0x3000u

static inline void reg_set_bits(uint32_t addr, uint32_t mask) {
    MMIO32(addr + REG_ALIAS_SET) = mask;
}
static inline void reg_clear_bits(uint32_t addr, uint32_t mask) {
    MMIO32(addr + REG_ALIAS_CLR) = mask;
}

// ---------------------------------------------------------------------------
// RESETS (2.14): every peripheral starts held in reset; we release the ones
// we need. Writing 1 to a bit holds that block in reset, 0 releases it.
// ---------------------------------------------------------------------------
#define RESETS_BASE        0x4000c000u
#define RESETS_RESET       (RESETS_BASE + 0x0)
#define RESETS_RESET_DONE  (RESETS_BASE + 0x8)

#define RESET_IO_BANK0     (1u << 5)
#define RESET_PADS_BANK0   (1u << 8)
#define RESET_PLL_SYS      (1u << 12)
#define RESET_TIMER        (1u << 21)
#define RESET_UART0        (1u << 22)

// ---------------------------------------------------------------------------
// IO_BANK0 (2.19.6): picks which peripheral drives each GPIO pin.
// ---------------------------------------------------------------------------
#define IO_BANK0_BASE      0x40014000u
#define GPIO_CTRL(n)       (IO_BANK0_BASE + 0x04 + 8u * (n))
#define GPIO_FUNC_UART     2u
#define GPIO_FUNC_SIO      5u   // software-controlled I/O (plain GPIO)

// ---------------------------------------------------------------------------
// SIO (2.3.1): single-cycle I/O block, private to each core. Note it is NOT
// at 0x4xxxxxxx and has no atomic aliases; it has its own SET/CLR registers.
// ---------------------------------------------------------------------------
#define SIO_BASE           0xd0000000u
#define SIO_CPUID          (SIO_BASE + 0x000)
#define SIO_GPIO_OUT_SET   (SIO_BASE + 0x014)
#define SIO_GPIO_OUT_CLR   (SIO_BASE + 0x018)
#define SIO_GPIO_OUT_XOR   (SIO_BASE + 0x01c)
#define SIO_GPIO_OE_SET    (SIO_BASE + 0x024)

#endif

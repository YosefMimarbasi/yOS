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

// Spin until (register & mask) == value.
static inline void reg_wait(uint32_t addr, uint32_t mask, uint32_t value) {
    while ((MMIO32(addr) & mask) != value) {
    }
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

// Release the given blocks from reset and wait until they are ready.
static inline void unreset_blocks(uint32_t mask) {
    reg_clear_bits(RESETS_RESET, mask);
    reg_wait(RESETS_RESET_DONE, mask, mask);
}

// Put blocks into reset and take them out again (a clean restart).
static inline void reset_blocks(uint32_t mask) {
    reg_set_bits(RESETS_RESET, mask);
    unreset_blocks(mask);
}

// ---------------------------------------------------------------------------
// SYSINFO (2.20): read-only chip identification.
// ---------------------------------------------------------------------------
#define SYSINFO_CHIP_ID    0x40000000u

// ---------------------------------------------------------------------------
// XOSC (2.16): the 12 MHz crystal oscillator. Accurate, unlike the ring
// oscillator (ROSC) the chip boots from, whose frequency drifts with
// temperature and voltage.
// ---------------------------------------------------------------------------
#define XOSC_BASE          0x40024000u
#define XOSC_CTRL          (XOSC_BASE + 0x00)
#define XOSC_STATUS        (XOSC_BASE + 0x04)
#define XOSC_STARTUP       (XOSC_BASE + 0x0c)
#define XOSC_CTRL_FREQ_1_15MHZ   0xaa0u
#define XOSC_CTRL_ENABLE         (0xfabu << 12)
#define XOSC_STATUS_STABLE       (1u << 31)

// ---------------------------------------------------------------------------
// PLL_SYS (2.18): multiplies 12 MHz up to a fast system clock.
//   output = (12 MHz / REFDIV) * FBDIV / (POSTDIV1 * POSTDIV2)
// ---------------------------------------------------------------------------
#define PLL_SYS_BASE       0x40028000u
#define PLL_CS             (PLL_SYS_BASE + 0x0)
#define PLL_PWR            (PLL_SYS_BASE + 0x4)
#define PLL_FBDIV_INT      (PLL_SYS_BASE + 0x8)
#define PLL_PRIM           (PLL_SYS_BASE + 0xc)
#define PLL_CS_LOCK        (1u << 31)
#define PLL_PWR_PD         (1u << 0)   // main power-down
#define PLL_PWR_POSTDIVPD  (1u << 3)   // post-divider power-down
#define PLL_PWR_VCOPD      (1u << 5)   // VCO power-down

// ---------------------------------------------------------------------------
// CLOCKS (2.15): routes oscillators/PLLs to each clock domain. Each clock
// has CTRL (source select), DIV (divider) and SELECTED (one-hot: which
// source is actually in use right now) registers.
// ---------------------------------------------------------------------------
#define CLOCKS_BASE        0x40008000u
#define CLK_REF_CTRL       (CLOCKS_BASE + 0x30)
#define CLK_REF_DIV        (CLOCKS_BASE + 0x34)
#define CLK_REF_SELECTED   (CLOCKS_BASE + 0x38)
#define CLK_SYS_CTRL       (CLOCKS_BASE + 0x3c)
#define CLK_SYS_DIV        (CLOCKS_BASE + 0x40)
#define CLK_SYS_SELECTED   (CLOCKS_BASE + 0x44)
#define CLK_PERI_CTRL      (CLOCKS_BASE + 0x48)
#define CLK_SYS_RESUS_CTRL (CLOCKS_BASE + 0x78)

#define CLK_REF_SRC_ROSC   0u
#define CLK_REF_SRC_XOSC   2u
#define CLK_SYS_SRC_REF    0u          // glitch-free mux: clk_ref
#define CLK_SYS_SRC_AUX    1u          // glitch-free mux: auxiliary source
#define CLK_SYS_AUX_PLL_SYS (0u << 5)
#define CLK_PERI_ENABLE    (1u << 11)
#define CLK_PERI_AUX_SYS   (0u << 5)

// ---------------------------------------------------------------------------
// WATCHDOG (4.7): we only use its tick generator, which divides clk_ref down
// to 1 MHz to drive the microsecond TIMER.
// ---------------------------------------------------------------------------
#define WATCHDOG_BASE      0x40058000u
#define WATCHDOG_TICK      (WATCHDOG_BASE + 0x2c)
#define WATCHDOG_TICK_ENABLE (1u << 9)

// ---------------------------------------------------------------------------
// TIMER (4.6): a 64-bit counter that increments once per microsecond.
// ---------------------------------------------------------------------------
#define TIMER_BASE         0x40054000u
#define TIMER_TIMERAWH     (TIMER_BASE + 0x24)
#define TIMER_TIMERAWL     (TIMER_BASE + 0x28)

// ---------------------------------------------------------------------------
// UART0 (4.2): an ARM PrimeCell PL011 UART.
// ---------------------------------------------------------------------------
#define UART0_BASE         0x40034000u
#define UART_DR            (UART0_BASE + 0x00)  // data: write = send, read = receive
#define UART_FR            (UART0_BASE + 0x18)  // flags
#define UART_IBRD          (UART0_BASE + 0x24)  // integer baud divisor
#define UART_FBRD          (UART0_BASE + 0x28)  // fractional baud divisor (/64)
#define UART_LCR_H         (UART0_BASE + 0x2c)  // line control
#define UART_CR            (UART0_BASE + 0x30)  // control
#define UART_IFLS          (UART0_BASE + 0x34)  // FIFO level that triggers an IRQ
#define UART_IMSC          (UART0_BASE + 0x38)  // interrupt mask (1 = enabled)
#define UART_MIS           (UART0_BASE + 0x40)  // masked interrupt status
#define UART_ICR           (UART0_BASE + 0x44)  // interrupt clear
#define UART_INT_RX        (1u << 4)   // RX FIFO reached its trigger level
#define UART_INT_TX        (1u << 5)   // TX FIFO drained to its trigger level
#define UART_INT_RT        (1u << 6)   // receive timeout: data waiting, line idle
#define UART_FR_RXFE       (1u << 4)   // receive FIFO empty
#define UART_FR_TXFF       (1u << 5)   // transmit FIFO full
#define UART_LCR_H_FEN     (1u << 4)   // enable the 32-byte FIFOs
#define UART_LCR_H_WLEN8   (3u << 5)   // 8 data bits
#define UART_CR_UARTEN     (1u << 0)
#define UART_CR_TXE        (1u << 8)
#define UART_CR_RXE        (1u << 9)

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

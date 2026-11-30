// clocks.c - configure the clock tree.
//
//   12 MHz crystal (XOSC) --+--> clk_ref  (12 MHz) --> watchdog tick --> TIMER (1 MHz)
//                           |
//                           +--> PLL_SYS x125 /12 --> clk_sys (125 MHz) --> CPU, buses
//                                                        |
//                                                        +--> clk_peri (125 MHz) --> UART
//
// The order matters: never pull the rug out from under a clock that is in
// use. We first move clk_sys and clk_ref onto safe sources, reprogram the
// PLL, and only then switch them over.
#include "hal/clocks.h"
#include "hal/rp2040.h"

static void xosc_init(void) {
    MMIO32(XOSC_CTRL) = XOSC_CTRL_FREQ_1_15MHZ;
    // Startup delay in units of 256 crystal cycles: ~1 ms of settling time.
    MMIO32(XOSC_STARTUP) = (XOSC_HZ / 1000 + 128) / 256;
    reg_set_bits(XOSC_CTRL, XOSC_CTRL_ENABLE);
    reg_wait(XOSC_STATUS, XOSC_STATUS_STABLE, XOSC_STATUS_STABLE);
}

// VCO = 12 MHz * 125 = 1500 MHz (must be 750..1600 MHz),
// output = 1500 MHz / (6 * 2) = 125 MHz.
static void pll_sys_init(void) {
    reset_blocks(RESET_PLL_SYS);

    MMIO32(PLL_CS) = 1;                 // REFDIV = 1
    MMIO32(PLL_FBDIV_INT) = 125;        // feedback divider (the multiplier)
    reg_clear_bits(PLL_PWR, PLL_PWR_PD | PLL_PWR_VCOPD);   // power up the VCO
    reg_wait(PLL_CS, PLL_CS_LOCK, PLL_CS_LOCK);            // wait for lock

    MMIO32(PLL_PRIM) = (6u << 16) | (2u << 12);            // POSTDIV1=6, POSTDIV2=2
    reg_clear_bits(PLL_PWR, PLL_PWR_POSTDIVPD);            // power up post-dividers
}

void clocks_init(void) {
    MMIO32(CLK_SYS_RESUS_CTRL) = 0;     // disable the clock-failure "resuscitator"

    xosc_init();

    // Park clk_sys on clk_ref, and clk_ref on the ring oscillator, while the
    // PLL is reconfigured. SELECTED confirms the glitch-free switch happened.
    reg_clear_bits(CLK_SYS_CTRL, 1u);
    reg_wait(CLK_SYS_SELECTED, 0xffffffffu, 1u << CLK_SYS_SRC_REF);
    reg_clear_bits(CLK_REF_CTRL, 3u);
    reg_wait(CLK_REF_SELECTED, 0xffffffffu, 1u << CLK_REF_SRC_ROSC);

    pll_sys_init();

    // clk_ref <- XOSC, divide by 1.
    MMIO32(CLK_REF_DIV) = 1u << 8;
    MMIO32(CLK_REF_CTRL) = CLK_REF_SRC_XOSC;
    reg_wait(CLK_REF_SELECTED, 0xffffffffu, 1u << CLK_REF_SRC_XOSC);

    // clk_sys <- PLL_SYS. Choose the aux source while still running from
    // clk_ref, then flip the glitch-free mux over to aux.
    MMIO32(CLK_SYS_DIV) = 1u << 8;
    MMIO32(CLK_SYS_CTRL) = CLK_SYS_AUX_PLL_SYS | CLK_SYS_SRC_REF;
    MMIO32(CLK_SYS_CTRL) = CLK_SYS_AUX_PLL_SYS | CLK_SYS_SRC_AUX;
    reg_wait(CLK_SYS_SELECTED, 0xffffffffu, 1u << CLK_SYS_SRC_AUX);

    // clk_peri <- clk_sys. (It has no glitch-free mux: disable, switch, enable.)
    MMIO32(CLK_PERI_CTRL) = 0;
    MMIO32(CLK_PERI_CTRL) = CLK_PERI_ENABLE | CLK_PERI_AUX_SYS;

    // Watchdog tick: divide clk_ref (12 MHz) by 12 -> 1 MHz for the TIMER.
    MMIO32(WATCHDOG_TICK) = WATCHDOG_TICK_ENABLE | (XOSC_HZ / 1000000u);
}

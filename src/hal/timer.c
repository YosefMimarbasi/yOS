// timer.c - read the 64-bit microsecond TIMER.
#include "hal/timer.h"
#include "hal/rp2040.h"

void timer_init(void) {
    unreset_blocks(RESET_TIMER);   // the counter starts at 0 and runs from here
}

uint64_t timer_us(void) {
    // The counter is 64 bits but we can only read 32 at a time. If the low
    // word wraps between our two reads we would get garbage, so read
    // high-low-high and retry until the high word is stable.
    uint32_t hi, lo;
    do {
        hi = MMIO32(TIMER_TIMERAWH);
        lo = MMIO32(TIMER_TIMERAWL);
    } while (hi != MMIO32(TIMER_TIMERAWH));
    return ((uint64_t)hi << 32) | lo;
}

void timer_delay_us(uint32_t us) {
    // Unsigned subtraction handles the 32-bit wrap-around correctly.
    uint32_t start = MMIO32(TIMER_TIMERAWL);
    while (MMIO32(TIMER_TIMERAWL) - start < us) {
    }
}

// timer.h - the RP2040's free-running microsecond counter.
#ifndef HAL_TIMER_H
#define HAL_TIMER_H

#include <stdint.h>

void     timer_init(void);
uint64_t timer_us(void);          // microseconds since boot
void     timer_delay_us(uint32_t us);

#endif

// console.h - interrupt-driven console on UART0.
#ifndef KERNEL_CONSOLE_H
#define KERNEL_CONSOLE_H

#include <stdbool.h>
#include <stdint.h>

// Semaphore id 0 is created by console_init() and counts received bytes:
// a task waits on it to sleep until input arrives.
#define SEM_CONSOLE_RX 0u

void console_init(void);
int  console_getc_nonblock(void);  // -1 if no input is waiting
bool console_rx_available(void);

// Queue bytes for transmission (kernel context). The whole buffer goes in
// at once, so output from different tasks never interleaves mid-line. If
// there is not enough room the caller blocks, and E_AGAIN is returned when
// it is woken: try again.
uint32_t console_write(const char *buf, uint32_t len);

// Polled output for kprintf(): first drains whatever is queued (so messages
// stay in order), then writes the character directly.
void console_putc_sync(char c);

#endif

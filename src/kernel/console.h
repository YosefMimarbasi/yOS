// console.h - interrupt-driven console on UART0.
#ifndef KERNEL_CONSOLE_H
#define KERNEL_CONSOLE_H

#include <stdbool.h>

void console_init(void);
int  console_getc_nonblock(void);  // -1 if no input is waiting
bool console_rx_available(void);

#endif

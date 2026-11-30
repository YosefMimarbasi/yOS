// uart.h - polled driver for UART0 on GPIO0 (TX) and GPIO1 (RX).
#ifndef HAL_UART_H
#define HAL_UART_H

#include <stdbool.h>
#include <stdint.h>

#define UART_BAUD 115200u

void uart_init(uint32_t baud);
void uart_putc(char c);           // waits while the TX FIFO is full
int  uart_getc_nonblock(void);    // returns -1 if nothing has arrived
bool uart_rx_ready(void);
void uart_enable_rx_irq(void);    // the ISR itself lives in kernel/console.c

#endif

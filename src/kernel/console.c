// console.c - receive characters by interrupt instead of polling.
//
// When a byte arrives, the UART raises IRQ 20. The CPU stops whatever it was
// doing, runs isr_uart0(), which moves the bytes from the small hardware FIFO
// into a larger software ring buffer, and then resumes. The main program
// reads from the ring buffer whenever it likes, and can sleep (WFI) when
// there is nothing to do instead of spinning.
#include "kernel/console.h"
#include "arch/cm0.h"
#include "hal/rp2040.h"
#include "hal/uart.h"
#include "lib/ringbuf.h"

static struct ringbuf rx_buf;

// Defining a function with this exact name replaces the weak default in the
// vector table (see boot/startup.c).
void isr_uart0(void) {
    while (uart_rx_ready()) {
        ringbuf_put(&rx_buf, (uint8_t)(MMIO32(UART_DR) & 0xffu));
    }
    // Reading the FIFO empty clears the RX interrupt; the receive-timeout
    // interrupt must be cleared explicitly.
    MMIO32(UART_ICR) = UART_INT_RX | UART_INT_RT;
}

void console_init(void) {
    uart_enable_rx_irq();
    nvic_set_priority(IRQ_UART0, PRIO_LOW);
    nvic_enable(IRQ_UART0);
}

bool console_rx_available(void) {
    return !ringbuf_empty(&rx_buf);
}

int console_getc_nonblock(void) {
    return ringbuf_get(&rx_buf);
}

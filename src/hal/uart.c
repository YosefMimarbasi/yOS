// uart.c - UART0: 115200 baud, 8 data bits, no parity, 1 stop bit ("8N1").
#include "hal/uart.h"
#include "hal/clocks.h"
#include "hal/rp2040.h"

void uart_init(uint32_t baud) {
    reset_blocks(RESET_UART0);
    unreset_blocks(RESET_IO_BANK0 | RESET_PADS_BANK0);

    // Route GPIO0/GPIO1 to UART0's TX/RX signals.
    MMIO32(GPIO_CTRL(0)) = GPIO_FUNC_UART;
    MMIO32(GPIO_CTRL(1)) = GPIO_FUNC_UART;

    // Baud divisor = clk_peri / (16 * baud), as a 16.6 fixed-point number.
    // Computing 8 * clk / baud keeps one extra bit for correct rounding:
    //   125 MHz / (16 * 115200) = 67.817  ->  IBRD = 67, FBRD = 52 (52/64 = .8125)
    uint32_t div = (8u * CLK_PERI_HZ) / baud;
    uint32_t ibrd = div >> 7;
    uint32_t fbrd = ((div & 0x7fu) + 1u) / 2u;
    MMIO32(UART_IBRD) = ibrd;
    MMIO32(UART_FBRD) = fbrd;

    // Writing LCR_H also latches the divisors, so it must come after them.
    MMIO32(UART_LCR_H) = UART_LCR_H_WLEN8 | UART_LCR_H_FEN;
    MMIO32(UART_CR) = UART_CR_UARTEN | UART_CR_TXE | UART_CR_RXE;
}

void uart_putc(char c) {
    while (MMIO32(UART_FR) & UART_FR_TXFF) {
        // TX FIFO full: wait for the hardware to shift a byte out.
    }
    MMIO32(UART_DR) = (uint8_t)c;
}

void uart_enable_rx_irq(void) {
    // Interrupt when the RX FIFO is 1/8 full (4 bytes)...
    MMIO32(UART_IFLS) = 0;
    // ...or when at least one byte has sat there for 32 bit-times with the
    // line idle (the "receive timeout"). A single keypress never fills the
    // FIFO to 4, so without RT you would not see it until 3 more arrived.
    MMIO32(UART_IMSC) = UART_INT_RX | UART_INT_RT;
}

bool uart_rx_ready(void) {
    return !(MMIO32(UART_FR) & UART_FR_RXFE);
}

int uart_getc_nonblock(void) {
    if (!uart_rx_ready()) {
        return -1;
    }
    return (int)(MMIO32(UART_DR) & 0xffu); // upper bits hold error flags
}

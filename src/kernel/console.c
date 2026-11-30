// console.c - fully interrupt-driven UART console.
//
// Receive:  the UART interrupt moves bytes from the hardware FIFO into rx_buf
//           and posts the RX semaphore once per byte. A task that wants input
//           waits on that semaphore, so it sleeps (using no CPU) until a key
//           arrives, instead of polling.
//
// Transmit: tasks copy their text into tx_buf and return immediately. The
//           UART raises a TX interrupt whenever its FIFO runs low, and the
//           handler refills it from tx_buf. A task only waits if tx_buf is
//           full. Nobody ever spins on the UART's "FIFO full" flag.
#include "kernel/console.h"
#include "arch/cm0.h"
#include "hal/rp2040.h"
#include "hal/uart.h"
#include "kernel/sched.h"
#include "kernel/sync.h"
#include "lib/kprintf.h"
#include "lib/ringbuf.h"

static struct ringbuf rx_buf;
static struct ringbuf tx_buf;
static struct list_node tx_waiters;   // tasks waiting for room in tx_buf
static struct semaphore *rx_sem;

// Move queued bytes into the hardware FIFO until one of them is full/empty.
// Runs in the ISR or in kernel context (same priority, so never both).
static void tx_fill_fifo(void) {
    while (!ringbuf_empty(&tx_buf) && !(MMIO32(UART_FR) & UART_FR_TXFF)) {
        MMIO32(UART_DR) = (uint32_t)ringbuf_get(&tx_buf);
    }
    if (ringbuf_empty(&tx_buf)) {
        reg_clear_bits(UART_IMSC, UART_INT_TX);   // nothing left: stop TX IRQs
    } else {
        reg_set_bits(UART_IMSC, UART_INT_TX);     // call us when the FIFO drains
    }
    // Once the buffer is at least half empty, let blocked writers retry.
    if (!list_empty(&tx_waiters) && ringbuf_count(&tx_buf) <= RINGBUF_SIZE / 2) {
        sched_wake_all(&tx_waiters, E_AGAIN);
    }
}

// Defining a function with this exact name replaces the weak default in the
// vector table (see boot/startup.c).
void isr_uart0(void) {
    while (uart_rx_ready()) {
        uint8_t c = (uint8_t)(MMIO32(UART_DR) & 0xffu);
        if (ringbuf_put(&rx_buf, c)) {
            sem_post(rx_sem);    // one more byte available
        }
    }
    // Reading the FIFO empty clears the RX interrupt; the receive-timeout
    // interrupt must be cleared explicitly.
    MMIO32(UART_ICR) = UART_INT_RX | UART_INT_RT;
    tx_fill_fifo();
}

void console_init(void) {
    list_init(&tx_waiters);
    rx_sem = sem_get((uint32_t)sem_create(0));   // first semaphore: id 0
    console_set_output(console_putc_sync);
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

uint32_t console_write(const char *buf, uint32_t len) {
    // Each '\n' goes out as "\r\n", which terminals need.
    uint32_t need = len;
    for (uint32_t i = 0; i < len; i++) {
        if (buf[i] == '\n') need++;
    }
    uint32_t space = RINGBUF_SIZE - ringbuf_count(&tx_buf);

    uint32_t n = 0;
    if (need <= space) {
        n = len;                              // the common case: all of it
    } else if (need > RINGBUF_SIZE) {
        // Too long to ever fit at once: send what fits now (not atomic).
        for (uint32_t used = 0; n < len; n++) {
            used += buf[n] == '\n' ? 2 : 1;
            if (used > space) break;
        }
    }
    if (n == 0) {
        sched_block(&tx_waiters, WAIT_FOREVER);
        return E_AGAIN;                       // woken when there is room
    }
    for (uint32_t i = 0; i < n; i++) {
        if (buf[i] == '\n') ringbuf_put(&tx_buf, '\r');
        ringbuf_put(&tx_buf, (uint8_t)buf[i]);
    }
    // The PL011 does not raise a TX interrupt merely because TX interrupts
    // were enabled; it only fires when the FIFO level falls. So we "prime"
    // it by filling the FIFO ourselves.
    tx_fill_fifo();
    return n;
}

void console_putc_sync(char c) {
    uint32_t s = irq_save();
    while (!ringbuf_empty(&tx_buf)) {         // drain earlier output first
        uart_putc((char)ringbuf_get(&tx_buf));
    }
    uart_putc(c);
    irq_restore(s);
}

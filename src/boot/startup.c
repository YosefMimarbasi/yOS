// startup.c - the vector table and the reset handler.
//
// After boot2 finishes, the CPU (just like after a real reset) reads two words
// from the vector table: the initial stack pointer and the address of
// reset_handler(). reset_handler() prepares RAM for C code, then calls main().

#include <stdint.h>

// Symbols defined by the linker script (memmap.ld). They have no storage of
// their own; only their *addresses* mean something, so we always use &symbol.
extern uint32_t __data_start, __data_end, __data_load;
extern uint32_t __bss_start, __bss_end;
extern uint32_t __stack_top;

int main(void);

void reset_handler(void);

// Any exception or interrupt that nobody has claimed ends up here. Spinning
// forever is crude but safe: a debugger will show you exactly where you are.
void default_handler(void) {
    for (;;) {
    }
}

// Every handler below is a "weak alias" for default_handler: if some other
// file defines a function with the same name (say, systick_handler), the
// linker uses that one instead. This lets drivers claim interrupts simply by
// defining the right function.
#define WEAK_HANDLER(name) void name(void) __attribute__((weak, alias("default_handler")))

// Cortex-M0+ system exceptions
WEAK_HANDLER(nmi_handler);
WEAK_HANDLER(hardfault_handler);
WEAK_HANDLER(svc_handler);
WEAK_HANDLER(pendsv_handler);
WEAK_HANDLER(systick_handler);

// RP2040 peripheral interrupts (datasheet section 2.3.2), IRQ 0 to 25
WEAK_HANDLER(isr_timer0);   WEAK_HANDLER(isr_timer1);
WEAK_HANDLER(isr_timer2);   WEAK_HANDLER(isr_timer3);
WEAK_HANDLER(isr_pwm_wrap); WEAK_HANDLER(isr_usbctrl);
WEAK_HANDLER(isr_xip);      WEAK_HANDLER(isr_pio0_0);
WEAK_HANDLER(isr_pio0_1);   WEAK_HANDLER(isr_pio1_0);
WEAK_HANDLER(isr_pio1_1);   WEAK_HANDLER(isr_dma_0);
WEAK_HANDLER(isr_dma_1);    WEAK_HANDLER(isr_io_bank0);
WEAK_HANDLER(isr_io_qspi);  WEAK_HANDLER(isr_sio_proc0);
WEAK_HANDLER(isr_sio_proc1);WEAK_HANDLER(isr_clocks);
WEAK_HANDLER(isr_spi0);     WEAK_HANDLER(isr_spi1);
WEAK_HANDLER(isr_uart0);    WEAK_HANDLER(isr_uart1);
WEAK_HANDLER(isr_adc_fifo); WEAK_HANDLER(isr_i2c0);
WEAK_HANDLER(isr_i2c1);     WEAK_HANDLER(isr_rtc);

typedef void (*vector_t)(void);

// The vector table itself. The "section" attribute puts it in .vectors, which
// the linker script places at 0x10000100. "used" stops the compiler from
// deleting it (nothing in C ever references it; only the hardware does).
__attribute__((section(".vectors"), used))
const vector_t vector_table[16 + 26] = {
    (vector_t)&__stack_top, //  0: initial main stack pointer
    reset_handler,          //  1: reset
    nmi_handler,            //  2: non-maskable interrupt
    hardfault_handler,      //  3: hard fault (any error on the M0+)
    0, 0, 0, 0, 0, 0, 0,    //  4-10: reserved on ARMv6-M
    svc_handler,            // 11: supervisor call (the "svc" instruction)
    0, 0,                   // 12-13: reserved
    pendsv_handler,         // 14: pendable service call (context switches)
    systick_handler,        // 15: system tick timer
    // 16 + n: external interrupt (IRQ) n
    isr_timer0, isr_timer1, isr_timer2, isr_timer3,
    isr_pwm_wrap, isr_usbctrl, isr_xip,
    isr_pio0_0, isr_pio0_1, isr_pio1_0, isr_pio1_1,
    isr_dma_0, isr_dma_1, isr_io_bank0, isr_io_qspi,
    isr_sio_proc0, isr_sio_proc1, isr_clocks,
    isr_spi0, isr_spi1, isr_uart0, isr_uart1,
    isr_adc_fifo, isr_i2c0, isr_i2c1, isr_rtc,
};

void reset_handler(void) {
    // 1. Copy initial values of .data from flash (load address) to RAM.
    uint32_t *src = &__data_load;
    uint32_t *dst = &__data_start;
    while (dst < &__data_end) {
        *dst++ = *src++;
    }

    // 2. Zero .bss. C guarantees that uninitialised globals start at 0.
    for (dst = &__bss_start; dst < &__bss_end;) {
        *dst++ = 0;
    }

    // 3. RAM is ready: from here on, ordinary C works.
    main();

    // main() should never return; if it does, park the CPU.
    for (;;) {
    }
}

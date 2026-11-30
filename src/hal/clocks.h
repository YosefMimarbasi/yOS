// clocks.h - bring the RP2040 from its ~6 MHz boot clock up to 125 MHz.
#ifndef HAL_CLOCKS_H
#define HAL_CLOCKS_H

#include <stdint.h>

#define XOSC_HZ     12000000u    // crystal on the Pico board
#define CLK_SYS_HZ  125000000u   // CPU and bus clock after clocks_init()
#define CLK_PERI_HZ CLK_SYS_HZ   // clock for UART/SPI/I2C

void clocks_init(void);

#endif

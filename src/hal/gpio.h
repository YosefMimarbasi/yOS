// gpio.h - minimal GPIO output driver.
#ifndef HAL_GPIO_H
#define HAL_GPIO_H

#include <stdbool.h>
#include <stdint.h>

#define LED_PIN 25   // the green LED on a (non-W) Raspberry Pi Pico

void gpio_init_output(uint32_t pin);
void gpio_put(uint32_t pin, bool value);
void gpio_toggle(uint32_t pin);

#endif

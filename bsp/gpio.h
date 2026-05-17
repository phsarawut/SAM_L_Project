#ifndef GPIO_H
#define GPIO_H

#include <stdint.h>

void gpio_init(void);
void gpio_set_high(uint32_t group, uint32_t mask);
void gpio_set_low(uint32_t group, uint32_t mask);
void gpio_toggle(uint32_t group, uint32_t mask);

#endif

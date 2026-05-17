#ifndef SPI_H
#define SPI_H

#include <stdint.h>

void spi0_init(void);
void spi0_write8(uint8_t data);
void spi0_write16(uint16_t data);
void spi0_wait_idle(void);

#endif

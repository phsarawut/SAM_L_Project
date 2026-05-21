#ifndef SPI_H
#define SPI_H

#include <stdint.h>

void spi0_init(void);
void spi0_write8(uint8_t data);
void spi0_write16(uint16_t data);
void spi0_wait_idle(void);

/* Async DMA write: copies data to an internal buffer, starts DMAC transfer,
 * and returns immediately. Call spi0_dma_wait() before the next DMA write
 * or before de-asserting CS. */
void spi0_write_dma(const uint8_t *data, uint16_t length);

/* Block until the current DMA transfer is complete and the shift register
 * is empty. No-op when no DMA transfer is in progress. */
void spi0_dma_wait(void);

#endif

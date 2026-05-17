#ifndef UART_H
#define UART_H

#include <stdint.h>

void uart3_init(void);
int uart3_read_byte(uint8_t *data);
void uart3_write_byte(uint8_t data);
void uart3_write(const uint8_t *data, uint16_t length);
void uart_write_bytes(const uint8_t *data, uint16_t length);

#endif

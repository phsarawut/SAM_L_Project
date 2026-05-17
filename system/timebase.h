#ifndef TIMEBASE_H
#define TIMEBASE_H

#include <stdint.h>

void timebase_init(void);
uint32_t millis(void);
uint8_t time_reached(uint32_t deadline);

#endif

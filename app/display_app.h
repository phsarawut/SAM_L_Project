#ifndef DISPLAY_APP_H
#define DISPLAY_APP_H

#include <stdint.h>

void display_app_task(void);
int display_app_ready(void);
int display_app_background_begin(uint16_t width, uint16_t height);
int display_app_background_write(const uint8_t *rgb565_be, uint16_t byte_count);
int display_app_background_end(void);
void display_app_set_clock_color(uint16_t rgb565);

#endif

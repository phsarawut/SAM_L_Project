#ifndef ST7789_H
#define ST7789_H

#include <stdint.h>

#define ST7789_SWRESET  0x01u
#define ST7789_SLPOUT   0x11u
#define ST7789_NORON    0x13u
#define ST7789_INVOFF   0x20u
#define ST7789_INVON    0x21u
#define ST7789_CASET    0x2Au
#define ST7789_RASET    0x2Bu
#define ST7789_RAMWR    0x2Cu
#define ST7789_MADCTL   0x36u
#define ST7789_COLMOD   0x3Au
#define ST7789_PORCTRL  0xB2u
#define ST7789_GCTRL    0xB7u
#define ST7789_VCOMS    0xBBu
#define ST7789_LCMCTRL  0xC0u
#define ST7789_VDVVRHEN 0xC2u
#define ST7789_VRHS     0xC3u
#define ST7789_VDVS     0xC4u
#define ST7789_FRCTRL2  0xC6u
#define ST7789_PWCTRL1  0xD0u
#define ST7789_PVGAMCTRL 0xE0u
#define ST7789_NVGAMCTRL 0xE1u
#define ST7789_DISPON   0x29u

void st7789_reset_low(void);
void st7789_reset_high(void);
void st7789_write_command(uint8_t command);
void st7789_write_command_data(uint8_t command, const uint8_t *data, uint32_t length);
void st7789_write_data16_stream(uint16_t data);
void st7789_begin_data_stream(void);
void st7789_end_data_stream(void);
void st7789_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void st7789_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color);
void st7789_fill_screen(uint16_t color);
void st7789_write_pixels_be_stream(const uint8_t *data, uint16_t byte_count);

#endif

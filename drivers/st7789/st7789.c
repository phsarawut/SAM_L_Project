#include "st7789.h"

#include "../../config/board_config.h"
#include "../../bsp/gpio.h"
#include "../../bsp/spi.h"
#include "saml21j18b.h"

static inline void lcd_cs_high(void)  { gpio_set_high(LCD_PORT_A, LCD_CS_MASK); }
static inline void lcd_cs_low(void)   { gpio_set_low(LCD_PORT_A, LCD_CS_MASK); }
static inline void lcd_dc_high(void)  { gpio_set_high(LCD_PORT_B, LCD_DC_MASK); }
static inline void lcd_dc_low(void)   { gpio_set_low(LCD_PORT_B, LCD_DC_MASK); }

void st7789_reset_low(void)
{
    gpio_set_low(LCD_PORT_B, LCD_RST_MASK);
}

void st7789_reset_high(void)
{
    gpio_set_high(LCD_PORT_B, LCD_RST_MASK);
}

void st7789_write_command(uint8_t command)
{
    lcd_cs_low();
    lcd_dc_low();
    spi0_write8(command);
    spi0_wait_idle();
    lcd_cs_high();
}

void st7789_write_command_data(uint8_t command, const uint8_t *data, uint32_t length)
{
    st7789_write_command(command);

    lcd_cs_low();
    lcd_dc_high();
    while (length-- != 0u) {
        spi0_write8(*data++);
    }
    spi0_wait_idle();
    lcd_cs_high();
}

void st7789_begin_data_stream(void)
{
    lcd_cs_low();
    lcd_dc_high();
}

void st7789_end_data_stream(void)
{
    spi0_dma_wait();   /* complete any pending DMA transfer */
    spi0_wait_idle();  /* ensure shift register is empty for polling-mode writes */
    lcd_cs_high();
}

void st7789_write_data16_stream(uint16_t data)
{
    spi0_write16(data);
}

void st7789_write_pixels_be_stream(const uint8_t *data, uint16_t byte_count)
{
    if (byte_count == 0u) {
        return;
    }
    /* Wait for any previous DMA chunk to finish, then kick off the next one.
     * CPU is free to run host_comm_task() between these calls, overlapping
     * USB receive with SPI transmit. */
    spi0_dma_wait();
    spi0_write_dma(data, byte_count);
}

void st7789_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t column_data[] = {
        (uint8_t)(x0 >> 8u), (uint8_t)x0,
        (uint8_t)(x1 >> 8u), (uint8_t)x1
    };
    uint8_t row_data[] = {
        (uint8_t)(y0 >> 8u), (uint8_t)y0,
        (uint8_t)(y1 >> 8u), (uint8_t)y1
    };

    st7789_write_command_data(ST7789_CASET, column_data, sizeof(column_data));
    st7789_write_command_data(ST7789_RASET, row_data, sizeof(row_data));
}

void st7789_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color)
{
    uint32_t pixel_count;

    if ((width == 0u) || (height == 0u) || (x >= LCD_WIDTH) || (y >= LCD_HEIGHT)) {
        return;
    }

    if ((x + width) > LCD_WIDTH) {
        width = (uint16_t)(LCD_WIDTH - x);
    }
    if ((y + height) > LCD_HEIGHT) {
        height = (uint16_t)(LCD_HEIGHT - y);
    }

    st7789_set_window(
        (uint16_t)(LCD_X_OFFSET + x),
        (uint16_t)(LCD_Y_OFFSET + y),
        (uint16_t)(LCD_X_OFFSET + x + width - 1u),
        (uint16_t)(LCD_Y_OFFSET + y + height - 1u));

    st7789_write_command(ST7789_RAMWR);
    st7789_begin_data_stream();

    pixel_count = (uint32_t)width * height;
    while (pixel_count-- != 0u) {
        st7789_write_data16_stream(color);
    }

    st7789_end_data_stream();
}

void st7789_fill_screen(uint16_t color)
{
    st7789_fill_rect(0u, 0u, LCD_WIDTH, LCD_HEIGHT, color);
}

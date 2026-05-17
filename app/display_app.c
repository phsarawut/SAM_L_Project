#include "display_app.h"

#include <stdint.h>

#include "../config/board_config.h"
#include "../drivers/st7789/st7789.h"
#include "../system/rtc_clock.h"
#include "../system/timebase.h"

typedef enum {
    DISPLAY_STATE_RESET_LOW,
    DISPLAY_STATE_RESET_HIGH,
    DISPLAY_STATE_SWRESET,
    DISPLAY_STATE_SLPOUT,
    DISPLAY_STATE_INIT_REGISTERS,
    DISPLAY_STATE_NORON,
    DISPLAY_STATE_DISPON,
    DISPLAY_STATE_SET_WINDOW,
    DISPLAY_STATE_FILL_START,
    DISPLAY_STATE_FILL_RUN,
    DISPLAY_STATE_RUN
} display_state_t;

#define COLOR_BLACK   0x0000u
#define COLOR_GREEN   0x07E0u
#define COLOR_CYAN    0x07FFu
#define COLOR_WHITE   0xFFFFu

static uint16_t display_clock_color = COLOR_GREEN;

#define SEG_A 0x01u
#define SEG_B 0x02u
#define SEG_C 0x04u
#define SEG_D 0x08u
#define SEG_E 0x10u
#define SEG_F 0x20u
#define SEG_G 0x40u

static void display_write_init_registers(void)
{
    uint8_t colmod = 0x55u;
    uint8_t madctl = LCD_MADCTL;
    uint8_t porctrl[] = { 0x0Cu, 0x0Cu, 0x00u, 0x33u, 0x33u };
    uint8_t gctrl = 0x35u;
    uint8_t vcoms = 0x19u;
    uint8_t lcmctrl = 0x2Cu;
    uint8_t vdvvrhen[] = { 0x01u, 0xFFu };
    uint8_t vrhs = 0x12u;
    uint8_t vdvs = 0x20u;
    uint8_t frctrl2 = 0x0Fu;
    uint8_t pwctrl1[] = { 0xA4u, 0xA1u };
    uint8_t pvgamctrl[] = {
        0xD0u, 0x04u, 0x0Du, 0x11u, 0x13u, 0x2Bu, 0x3Fu,
        0x54u, 0x4Cu, 0x18u, 0x0Du, 0x0Bu, 0x1Fu, 0x23u
    };
    uint8_t nvgamctrl[] = {
        0xD0u, 0x04u, 0x0Cu, 0x11u, 0x13u, 0x2Cu, 0x3Fu,
        0x44u, 0x51u, 0x2Fu, 0x1Fu, 0x1Fu, 0x20u, 0x23u
    };

    st7789_write_command_data(ST7789_COLMOD, &colmod, 1u);
    st7789_write_command_data(ST7789_MADCTL, &madctl, 1u);
    st7789_write_command_data(ST7789_PORCTRL, porctrl, sizeof(porctrl));
    st7789_write_command_data(ST7789_GCTRL, &gctrl, 1u);
    st7789_write_command_data(ST7789_VCOMS, &vcoms, 1u);
    st7789_write_command_data(ST7789_LCMCTRL, &lcmctrl, 1u);
    st7789_write_command_data(ST7789_VDVVRHEN, vdvvrhen, sizeof(vdvvrhen));
    st7789_write_command_data(ST7789_VRHS, &vrhs, 1u);
    st7789_write_command_data(ST7789_VDVS, &vdvs, 1u);
    st7789_write_command_data(ST7789_FRCTRL2, &frctrl2, 1u);
    st7789_write_command_data(ST7789_PWCTRL1, pwctrl1, sizeof(pwctrl1));
    st7789_write_command_data(ST7789_PVGAMCTRL, pvgamctrl, sizeof(pvgamctrl));
    st7789_write_command_data(ST7789_NVGAMCTRL, nvgamctrl, sizeof(nvgamctrl));

#if LCD_INVERT_COLORS
    st7789_write_command(ST7789_INVON);
#else
    st7789_write_command(ST7789_INVOFF);
#endif
}

static uint16_t demo_color_for_pixel(uint32_t pixel)
{
    (void)pixel;

    return COLOR_BLACK;
}

static uint8_t digit_segments(uint8_t digit)
{
    static const uint8_t segment_map[10] = {
        SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,
        SEG_B | SEG_C,
        SEG_A | SEG_B | SEG_D | SEG_E | SEG_G,
        SEG_A | SEG_B | SEG_C | SEG_D | SEG_G,
        SEG_B | SEG_C | SEG_F | SEG_G,
        SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,
        SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
        SEG_A | SEG_B | SEG_C,
        SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
        SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G
    };

    return segment_map[digit % 10u];
}

static void draw_segment(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint8_t on)
{
    st7789_fill_rect(x, y, width, height, on ? display_clock_color : COLOR_BLACK);
}

static void draw_digit(uint16_t x, uint16_t y, uint8_t digit)
{
    const uint16_t width = 34u;
    const uint16_t thickness = 6u;
    const uint16_t vertical = 22u;
    uint8_t segments = digit_segments(digit);
    uint16_t middle_y = (uint16_t)(y + thickness + vertical);
    uint16_t bottom_y = (uint16_t)(y + (2u * thickness) + (2u * vertical));
    uint16_t right_x = (uint16_t)(x + width - thickness);

    draw_segment((uint16_t)(x + thickness), y, (uint16_t)(width - (2u * thickness)), thickness, (segments & SEG_A) != 0u);
    draw_segment(right_x, (uint16_t)(y + thickness), thickness, vertical, (segments & SEG_B) != 0u);
    draw_segment(right_x, (uint16_t)(middle_y + thickness), thickness, vertical, (segments & SEG_C) != 0u);
    draw_segment((uint16_t)(x + thickness), bottom_y, (uint16_t)(width - (2u * thickness)), thickness, (segments & SEG_D) != 0u);
    draw_segment(x, (uint16_t)(middle_y + thickness), thickness, vertical, (segments & SEG_E) != 0u);
    draw_segment(x, (uint16_t)(y + thickness), thickness, vertical, (segments & SEG_F) != 0u);
    draw_segment((uint16_t)(x + thickness), middle_y, (uint16_t)(width - (2u * thickness)), thickness, (segments & SEG_G) != 0u);
}

static void draw_digit_small(uint16_t x, uint16_t y, uint8_t digit)
{
    const uint16_t width = 18u;
    const uint16_t thickness = 3u;
    const uint16_t vertical = 12u;
    uint8_t segments = digit_segments(digit);
    uint16_t middle_y = (uint16_t)(y + thickness + vertical);
    uint16_t bottom_y = (uint16_t)(y + (2u * thickness) + (2u * vertical));
    uint16_t right_x = (uint16_t)(x + width - thickness);

    draw_segment((uint16_t)(x + thickness), y, (uint16_t)(width - (2u * thickness)), thickness, (segments & SEG_A) != 0u);
    draw_segment(right_x, (uint16_t)(y + thickness), thickness, vertical, (segments & SEG_B) != 0u);
    draw_segment(right_x, (uint16_t)(middle_y + thickness), thickness, vertical, (segments & SEG_C) != 0u);
    draw_segment((uint16_t)(x + thickness), bottom_y, (uint16_t)(width - (2u * thickness)), thickness, (segments & SEG_D) != 0u);
    draw_segment(x, (uint16_t)(middle_y + thickness), thickness, vertical, (segments & SEG_E) != 0u);
    draw_segment(x, (uint16_t)(y + thickness), thickness, vertical, (segments & SEG_F) != 0u);
    draw_segment((uint16_t)(x + thickness), middle_y, (uint16_t)(width - (2u * thickness)), thickness, (segments & SEG_G) != 0u);
}

static void draw_colon(uint16_t x, uint16_t y)
{
    st7789_fill_rect(x, (uint16_t)(y + 18u), 6u, 6u, display_clock_color);
    st7789_fill_rect(x, (uint16_t)(y + 42u), 6u, 6u, display_clock_color);
}

static void draw_dash_small(uint16_t x, uint16_t y)
{
    st7789_fill_rect(x, (uint16_t)(y + 16u), 10u, 3u, display_clock_color);
}

static uint16_t draw_two_digits_small(uint16_t x, uint16_t y, uint8_t value)
{
    draw_digit_small(x, y, (uint8_t)(value / 10u));
    x = (uint16_t)(x + 22u);
    draw_digit_small(x, y, (uint8_t)(value % 10u));
    return (uint16_t)(x + 24u);
}

static void draw_time_digits(const rtc_time_t *time)
{
    uint16_t x = 25u;
    const uint16_t y = 88u;
    const uint16_t digit_gap = 6u;
    const uint16_t digit_width = 34u;
    const uint16_t colon_width = 12u;

    draw_digit(x, y, (uint8_t)(time->hour / 10u));
    x = (uint16_t)(x + digit_width + digit_gap);
    draw_digit(x, y, (uint8_t)(time->hour % 10u));
    x = (uint16_t)(x + digit_width + digit_gap);
    draw_colon((uint16_t)(x + 2u), y);
    x = (uint16_t)(x + colon_width + digit_gap);

    draw_digit(x, y, (uint8_t)(time->minute / 10u));
    x = (uint16_t)(x + digit_width + digit_gap);
    draw_digit(x, y, (uint8_t)(time->minute % 10u));
    x = (uint16_t)(x + digit_width + digit_gap);
    draw_colon((uint16_t)(x + 2u), y);
    x = (uint16_t)(x + colon_width + digit_gap);

    draw_digit(x, y, (uint8_t)(time->second / 10u));
    x = (uint16_t)(x + digit_width + digit_gap);
    draw_digit(x, y, (uint8_t)(time->second % 10u));
}

static void draw_date_digits(const rtc_time_t *time)
{
    uint16_t x = 55u;
    const uint16_t y = 174u;

    x = draw_two_digits_small(x, y, time->day);
    draw_dash_small(x, y);
    x = (uint16_t)(x + 16u);

    x = draw_two_digits_small(x, y, time->month);
    draw_dash_small(x, y);
    x = (uint16_t)(x + 16u);

    x = draw_two_digits_small(x, y, 20u);
    draw_digit_small(x, y, (uint8_t)(time->year / 10u));
    x = (uint16_t)(x + 22u);
    draw_digit_small(x, y, (uint8_t)(time->year % 10u));
}

static void draw_static_overlay(void)
{
    st7789_fill_rect(25u, 164u, 270u, 2u, COLOR_CYAN);
    st7789_fill_rect(25u, 216u, 270u, 2u, COLOR_CYAN);
}

static void draw_static_screen(void)
{
    st7789_fill_rect(0u, 0u, LCD_WIDTH, LCD_HEIGHT, COLOR_BLACK);
    draw_static_overlay();
}

static display_state_t state = DISPLAY_STATE_RESET_LOW;
static uint8_t background_stream_active;
static uint32_t background_pixels_written;
static uint8_t redraw_clock_requested = 1u;

int display_app_ready(void)
{
    return state == DISPLAY_STATE_RUN;
}

void display_app_set_clock_color(uint16_t rgb565)
{
    display_clock_color = rgb565;
    redraw_clock_requested = 1u;
}

int display_app_background_begin(uint16_t width, uint16_t height)
{
    if (state != DISPLAY_STATE_RUN) {
        return 0;
    }
    if ((width != LCD_WIDTH) || (height != LCD_HEIGHT)) {
        return 0;
    }

    background_stream_active = 1u;
    background_pixels_written = 0u;

    st7789_set_window(
        LCD_X_OFFSET,
        LCD_Y_OFFSET,
        LCD_X_OFFSET + LCD_WIDTH - 1u,
        LCD_Y_OFFSET + LCD_HEIGHT - 1u);
    st7789_write_command(ST7789_RAMWR);
    st7789_begin_data_stream();

    return 1;
}

int display_app_background_write(const uint8_t *rgb565_be, uint16_t byte_count)
{
    uint32_t pixel_count;
    uint32_t total_pixels = (uint32_t)LCD_WIDTH * LCD_HEIGHT;

    if ((background_stream_active == 0u) || ((byte_count & 1u) != 0u)) {
        return 0;
    }

    pixel_count = (uint32_t)byte_count / 2u;
    if ((background_pixels_written + pixel_count) > total_pixels) {
        return 0;
    }

    st7789_write_pixels_be_stream(rgb565_be, byte_count);
    background_pixels_written += pixel_count;

    return 1;
}

int display_app_background_end(void)
{
    uint32_t total_pixels = (uint32_t)LCD_WIDTH * LCD_HEIGHT;

    if (background_stream_active == 0u) {
        return 0;
    }

    st7789_end_data_stream();
    background_stream_active = 0u;

    if (background_pixels_written != total_pixels) {
        redraw_clock_requested = 1u;
        return 0;
    }

    draw_static_overlay();
    redraw_clock_requested = 1u;
    return 1;
}

void display_app_task(void)
{
    static uint32_t deadline;
    static uint32_t pixel_index;
    static uint8_t last_second = 0xFFu;

    switch (state) {
    case DISPLAY_STATE_RESET_LOW:
        st7789_reset_low();
        deadline = millis() + 20u;
        state = DISPLAY_STATE_RESET_HIGH;
        break;

    case DISPLAY_STATE_RESET_HIGH:
        if (time_reached(deadline)) {
            st7789_reset_high();
            deadline = millis() + 150u;
            state = DISPLAY_STATE_SWRESET;
        }
        break;

    case DISPLAY_STATE_SWRESET:
        if (time_reached(deadline)) {
            st7789_write_command(ST7789_SWRESET);
            deadline = millis() + 150u;
            state = DISPLAY_STATE_SLPOUT;
        }
        break;

    case DISPLAY_STATE_SLPOUT:
        if (time_reached(deadline)) {
            st7789_write_command(ST7789_SLPOUT);
            deadline = millis() + 120u;
            state = DISPLAY_STATE_INIT_REGISTERS;
        }
        break;

    case DISPLAY_STATE_INIT_REGISTERS:
        if (time_reached(deadline)) {
            display_write_init_registers();
            state = DISPLAY_STATE_NORON;
        }
        break;

    case DISPLAY_STATE_NORON:
        st7789_write_command(ST7789_NORON);
        deadline = millis() + 10u;
        state = DISPLAY_STATE_DISPON;
        break;

    case DISPLAY_STATE_DISPON:
        if (time_reached(deadline)) {
            st7789_write_command(ST7789_DISPON);
            deadline = millis() + 100u;
            state = DISPLAY_STATE_SET_WINDOW;
        }
        break;

    case DISPLAY_STATE_SET_WINDOW:
        if (time_reached(deadline)) {
            st7789_set_window(
                LCD_X_OFFSET,
                LCD_Y_OFFSET,
                LCD_X_OFFSET + LCD_WIDTH - 1u,
                LCD_Y_OFFSET + LCD_HEIGHT - 1u);
            state = DISPLAY_STATE_FILL_START;
        }
        break;

    case DISPLAY_STATE_FILL_START:
        pixel_index = 0u;
        st7789_write_command(ST7789_RAMWR);
        st7789_begin_data_stream();
        state = DISPLAY_STATE_FILL_RUN;
        break;

    case DISPLAY_STATE_FILL_RUN: {
        uint32_t chunk = 4096u; //= 512u;
        uint32_t total_pixels = LCD_WIDTH * LCD_HEIGHT;

        while ((chunk-- != 0u) && (pixel_index < total_pixels)) {
            st7789_write_data16_stream(demo_color_for_pixel(pixel_index));
            pixel_index++;
        }

        if (pixel_index >= total_pixels) {
            st7789_end_data_stream();
            draw_static_screen();
            state = DISPLAY_STATE_RUN;
        }
        break;
    }

    case DISPLAY_STATE_RUN: {
        rtc_time_t time;

        if (background_stream_active != 0u) {
            break;
        }

        rtc_clock_get_time(&time);
        if ((time.second != last_second) || (redraw_clock_requested != 0u)) {
            last_second = time.second;
            redraw_clock_requested = 0u;
            draw_time_digits(&time);
            draw_date_digits(&time);
        }
        break;
    }

    default:
        break;
    }
}

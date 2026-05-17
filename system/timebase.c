#include "timebase.h"

#include "../config/board_config.h"
#include "../bsp/gpio.h"
#include "saml21j18b.h"

static volatile uint32_t g_ms;

void SysTick_Handler(void)
{
    static uint32_t led_ticks;

    g_ms++;
    led_ticks++;

    if (led_ticks >= 500u) {
        led_ticks = 0u;
        gpio_toggle(LED0_PORT_GROUP, LED0_MASK);
    }
}

void timebase_init(void)
{
    if (SysTick_Config(CPU_CLOCK_HZ / 1000u) != 0u) {
        while (1) {
        }
    }
}

uint32_t millis(void)
{
    uint32_t now;

    __disable_irq();
    now = g_ms;
    __enable_irq();

    return now;
}

uint8_t time_reached(uint32_t deadline)
{
    return ((int32_t)(millis() - deadline) >= 0);
}

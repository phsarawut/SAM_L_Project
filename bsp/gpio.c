#include "gpio.h"

#include "../config/board_config.h"
#include "saml21j18b.h"

void gpio_set_high(uint32_t group, uint32_t mask)
{
    PORT_REGS->GROUP[group].PORT_OUTSET = mask;
}

void gpio_set_low(uint32_t group, uint32_t mask)
{
    PORT_REGS->GROUP[group].PORT_OUTCLR = mask;
}

void gpio_toggle(uint32_t group, uint32_t mask)
{
    PORT_REGS->GROUP[group].PORT_OUTTGL = mask;
}

void gpio_init(void)
{
    PORT_REGS->GROUP[LED0_PORT_GROUP].PORT_DIRSET = LED0_MASK;

    PORT_REGS->GROUP[LCD_PORT_A].PORT_DIRSET = LCD_CS_MASK;
    PORT_REGS->GROUP[LCD_PORT_B].PORT_DIRSET = LCD_RST_MASK | LCD_DC_MASK;

    gpio_set_high(LCD_PORT_A, LCD_CS_MASK);
    gpio_set_high(LCD_PORT_B, LCD_DC_MASK);
    gpio_set_high(LCD_PORT_B, LCD_RST_MASK);
}

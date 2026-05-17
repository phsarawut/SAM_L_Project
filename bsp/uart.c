#include "uart.h"

#include "../config/board_config.h"
#include "saml21j18b.h"

#define HOST_UART_GCLK_GENERATOR GCLK_PCHCTRL_GEN_GCLK2
#define PORT_PMUX_FUNC_C 2u

static void uart3_wait_sync(uint32_t mask)
{
    while ((SERCOM3_REGS->USART_INT.SERCOM_SYNCBUSY & mask) != 0u) {
    }
}

static uint16_t uart3_baud_value(uint32_t baud_rate)
{
    uint64_t value = 65536ull * (48000000ull - (16ull * baud_rate));

    return (uint16_t)(value / 48000000ull);
}

static void uart3_configure_pins(void)
{
    PORT_REGS->GROUP[HOST_UART_PORT_GROUP].PORT_PINCFG[HOST_UART_TX_PIN] = PORT_PINCFG_PMUXEN_Msk;
    PORT_REGS->GROUP[HOST_UART_PORT_GROUP].PORT_PINCFG[HOST_UART_RX_PIN] = PORT_PINCFG_PMUXEN_Msk;

    PORT_REGS->GROUP[HOST_UART_PORT_GROUP].PORT_PMUX[HOST_UART_TX_PIN / 2u] =
        (uint8_t)((PORT_PMUX_FUNC_C << PORT_PMUX_PMUXE_Pos) |
                  (PORT_PMUX_FUNC_C << PORT_PMUX_PMUXO_Pos));
}

void uart3_init(void)
{
    MCLK_REGS->MCLK_APBCMASK |= MCLK_APBCMASK_SERCOM3_Msk;

    GCLK_REGS->GCLK_PCHCTRL[SERCOM3_GCLK_ID_CORE] =
        HOST_UART_GCLK_GENERATOR | GCLK_PCHCTRL_CHEN_Msk;
    GCLK_REGS->GCLK_PCHCTRL[SERCOM3_GCLK_ID_SLOW] =
        GCLK_PCHCTRL_GEN_GCLK0 | GCLK_PCHCTRL_CHEN_Msk;

    uart3_configure_pins();

    SERCOM3_REGS->USART_INT.SERCOM_CTRLA = SERCOM_USART_INT_CTRLA_SWRST_Msk;
    uart3_wait_sync(SERCOM_USART_INT_SYNCBUSY_SWRST_Msk);

    SERCOM3_REGS->USART_INT.SERCOM_CTRLA =
        SERCOM_USART_INT_CTRLA_MODE_USART_INT_CLK |
        SERCOM_USART_INT_CTRLA_SAMPR_16X_ARITHMETIC |
        SERCOM_USART_INT_CTRLA_TXPO_PAD0 |
        SERCOM_USART_INT_CTRLA_RXPO_PAD1 |
        SERCOM_USART_INT_CTRLA_DORD_Msk;

    SERCOM3_REGS->USART_INT.SERCOM_CTRLB =
        SERCOM_USART_INT_CTRLB_TXEN_Msk |
        SERCOM_USART_INT_CTRLB_RXEN_Msk;
    uart3_wait_sync(SERCOM_USART_INT_SYNCBUSY_CTRLB_Msk);

    SERCOM3_REGS->USART_INT.SERCOM_BAUD = uart3_baud_value(HOST_UART_BAUD_RATE);

    SERCOM3_REGS->USART_INT.SERCOM_CTRLA |= SERCOM_USART_INT_CTRLA_ENABLE_Msk;
    uart3_wait_sync(SERCOM_USART_INT_SYNCBUSY_ENABLE_Msk);
}

int uart3_read_byte(uint8_t *data)
{
    uint16_t status;

    if ((SERCOM3_REGS->USART_INT.SERCOM_INTFLAG & SERCOM_USART_INT_INTFLAG_RXC_Msk) == 0u) {
        return 0;
    }

    status = SERCOM3_REGS->USART_INT.SERCOM_STATUS;
    if ((status & (SERCOM_USART_INT_STATUS_PERR_Msk |
                   SERCOM_USART_INT_STATUS_FERR_Msk |
                   SERCOM_USART_INT_STATUS_BUFOVF_Msk)) != 0u) {
        SERCOM3_REGS->USART_INT.SERCOM_STATUS = status;
        (void)SERCOM3_REGS->USART_INT.SERCOM_DATA;
        return 0;
    }

    *data = (uint8_t)SERCOM3_REGS->USART_INT.SERCOM_DATA;
    return 1;
}

void uart3_write_byte(uint8_t data)
{
    while ((SERCOM3_REGS->USART_INT.SERCOM_INTFLAG & SERCOM_USART_INT_INTFLAG_DRE_Msk) == 0u) {
    }

    SERCOM3_REGS->USART_INT.SERCOM_DATA = data;
}

void uart3_write(const uint8_t *data, uint16_t length)
{
    while (length-- != 0u) {
        uart3_write_byte(*data++);
    }
}

void uart_write_bytes(const uint8_t *data, uint16_t length)
{
    uart3_write(data, length);
}

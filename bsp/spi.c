#include "spi.h"

#include <string.h>

#include "../config/board_config.h"
#include "saml21j18b.h"

#define SERCOM0_SPI_BAUD 0u
#define SERCOM0_GCLK_GENERATOR GCLK_PCHCTRL_GEN_GCLK2
#define PORT_PMUX_FUNC_D 3u

/* -----------------------------------------------------------------------
 * SPI DMA (DMAC channel 0, SERCOM0 TX trigger)
 *
 * SAML21 DMAC descriptor layout is fixed by hardware (16 bytes, 128-bit
 * aligned). BTCTRL bit positions are from SAML21 datasheet Table 22-6:
 *   bit  0 : VALID
 *   bit 10 : SRCINC (source address increments each beat)
 * BEATSIZE defaults to 00 = BYTE (no bits needed).
 *
 * CHCTRLB bit positions from Table 22-11:
 *   bits 13:8  : TRIGSRC   (trigger source ID)
 *   bits 23:22 : TRIGACT   (2 = BEAT - one beat per DRE trigger)
 *
 * SRCADDR holds the END address of the source buffer when SRCINC=1.
 * DSTADDR holds the exact register address when DSTINC=0.
 * ----------------------------------------------------------------------- */

#define SPI_DMA_CHANNEL  0u
/* SERCOM0 TX trigger ID per SAML21 datasheet Table 22-8 */
#define SPI_DMA_TRIGSRC  2u
/* Maximum bytes per DMA call (matches HOST_COMM_MAX_PAYLOAD) */
#define SPI_DMA_BUF_SIZE 256u

/* BTCTRL raw bit masks */
#define SPI_BTCTRL_VALID   (1u << 0u)
#define SPI_BTCTRL_SRCINC  (1u << 10u)

/* CHCTRLB raw bit values */
#define SPI_CHCTRLB_TRIGSRC(x)  ((uint32_t)(x) << 8u)
#define SPI_CHCTRLB_TRIGACT_BEAT (2u << 22u)

typedef struct {
    uint16_t btctrl;
    uint16_t btcnt;
    uint32_t srcaddr;
    uint32_t dstaddr;
    uint32_t descaddr;
} spi_dma_desc_t;

static spi_dma_desc_t __attribute__((aligned(16))) spi_dma_base[1];
static spi_dma_desc_t __attribute__((aligned(16))) spi_dma_writeback[1];
static uint8_t spi_dma_buf[SPI_DMA_BUF_SIZE];
static uint8_t spi_dma_active;

/* ----------------------------------------------------------------------- */

static void spi0_wait_sync(uint32_t mask)
{
    while ((SERCOM0_REGS->SPIM.SERCOM_SYNCBUSY & mask) != 0u) {
    }
}

static void spi0_configure_pins(void)
{
    PORT_REGS->GROUP[LCD_PORT_A].PORT_PINCFG[LCD_MOSI_PIN] = PORT_PINCFG_PMUXEN_Msk;
    PORT_REGS->GROUP[LCD_PORT_A].PORT_PINCFG[LCD_SCK_PIN] = PORT_PINCFG_PMUXEN_Msk;

    PORT_REGS->GROUP[LCD_PORT_A].PORT_PMUX[LCD_MOSI_PIN / 2u] =
        (uint8_t)((PORT_PMUX_FUNC_D << PORT_PMUX_PMUXE_Pos) |
                  (PORT_PMUX_FUNC_D << PORT_PMUX_PMUXO_Pos));
}

static void dfll48m_enable(void)
{
    while ((OSCCTRL_REGS->OSCCTRL_STATUS & OSCCTRL_STATUS_DFLLRDY_Msk) == 0u) {
    }

    OSCCTRL_REGS->OSCCTRL_DFLLCTRL = 0u;
    while ((OSCCTRL_REGS->OSCCTRL_STATUS & OSCCTRL_STATUS_DFLLRDY_Msk) == 0u) {
    }

    OSCCTRL_REGS->OSCCTRL_DFLLCTRL = OSCCTRL_DFLLCTRL_ENABLE_Msk;
    while ((OSCCTRL_REGS->OSCCTRL_STATUS & OSCCTRL_STATUS_DFLLRDY_Msk) == 0u) {
    }
}

void spi0_init(void)
{
    MCLK_REGS->MCLK_APBCMASK |= MCLK_APBCMASK_SERCOM0_Msk;

    dfll48m_enable();

    GCLK_REGS->GCLK_GENCTRL[2] =
        GCLK_GENCTRL_SRC_DFLL48M |
        GCLK_GENCTRL_GENEN_Msk;
    while ((GCLK_REGS->GCLK_SYNCBUSY & GCLK_SYNCBUSY_GENCTRL2_Msk) != 0u) {
    }

    GCLK_REGS->GCLK_PCHCTRL[SERCOM0_GCLK_ID_CORE] =
        SERCOM0_GCLK_GENERATOR | GCLK_PCHCTRL_CHEN_Msk;
    GCLK_REGS->GCLK_PCHCTRL[SERCOM0_GCLK_ID_SLOW] =
        GCLK_PCHCTRL_GEN_GCLK0 | GCLK_PCHCTRL_CHEN_Msk;

    spi0_configure_pins();

    SERCOM0_REGS->SPIM.SERCOM_CTRLA = SERCOM_SPIM_CTRLA_SWRST_Msk;
    spi0_wait_sync(SERCOM_SPIM_SYNCBUSY_SWRST_Msk);

    SERCOM0_REGS->SPIM.SERCOM_CTRLA =
        SERCOM_SPIM_CTRLA_MODE_SPI_MASTER |
        SERCOM_SPIM_CTRLA_DOPO_PAD1 |
        SERCOM_SPIM_CTRLA_DIPO_PAD0;

    SERCOM0_REGS->SPIM.SERCOM_CTRLB = SERCOM_SPIM_CTRLB_CHSIZE_8_BIT;
    spi0_wait_sync(SERCOM_SPIM_SYNCBUSY_CTRLB_Msk);

    SERCOM0_REGS->SPIM.SERCOM_BAUD = SERCOM0_SPI_BAUD;

    SERCOM0_REGS->SPIM.SERCOM_CTRLA |= SERCOM_SPIM_CTRLA_ENABLE_Msk;
    spi0_wait_sync(SERCOM_SPIM_SYNCBUSY_ENABLE_Msk);

    /* --- DMAC initialisation for SPI TX (channel 0) --- */
    MCLK_REGS->MCLK_AHBMASK |= MCLK_AHBMASK_DMAC_Msk;

    DMAC_REGS->DMAC_CTRL = 0u;
    DMAC_REGS->DMAC_BASEADDR = (uint32_t)spi_dma_base;
    DMAC_REGS->DMAC_WRBADDR  = (uint32_t)spi_dma_writeback;
    DMAC_REGS->DMAC_CTRL = DMAC_CTRL_DMAENABLE_Msk | DMAC_CTRL_LVLEN0_Msk;

    /* Pre-configure channel: trigger source and action never change */
    DMAC_REGS->DMAC_CHID = SPI_DMA_CHANNEL;
    DMAC_REGS->DMAC_CHCTRLA = 0u;
    DMAC_REGS->DMAC_CHCTRLB = (uint32_t)(
        SPI_CHCTRLB_TRIGSRC(SPI_DMA_TRIGSRC) |
        SPI_CHCTRLB_TRIGACT_BEAT);
}

void spi0_write8(uint8_t data)
{
    while ((SERCOM0_REGS->SPIM.SERCOM_INTFLAG & SERCOM_SPIM_INTFLAG_DRE_Msk) == 0u) {
    }

    SERCOM0_REGS->SPIM.SERCOM_DATA = data;
}

void spi0_write16(uint16_t data)
{
    spi0_write8((uint8_t)(data >> 8u));
    spi0_write8((uint8_t)data);
}

void spi0_wait_idle(void)
{
    while ((SERCOM0_REGS->SPIM.SERCOM_INTFLAG & SERCOM_SPIM_INTFLAG_TXC_Msk) == 0u) {
    }
}

void spi0_write_dma(const uint8_t *data, uint16_t length)
{
    if (length == 0u) {
        return;
    }
    if (length > (uint16_t)SPI_DMA_BUF_SIZE) {
        length = (uint16_t)SPI_DMA_BUF_SIZE;
    }

    /* Copy to internal buffer so caller's buffer can be reused immediately */
    memcpy(spi_dma_buf, data, length);

    /* Fill descriptor (SRCADDR = end-of-buffer because SRCINC=1) */
    spi_dma_base[0].btctrl  = (uint16_t)(SPI_BTCTRL_VALID | SPI_BTCTRL_SRCINC);
    spi_dma_base[0].btcnt   = length;
    spi_dma_base[0].srcaddr  = (uint32_t)(spi_dma_buf + length);
    spi_dma_base[0].dstaddr  = (uint32_t)&SERCOM0_REGS->SPIM.SERCOM_DATA;
    spi_dma_base[0].descaddr = 0u;

    DMAC_REGS->DMAC_CHID = SPI_DMA_CHANNEL;
    DMAC_REGS->DMAC_CHINTFLAG = 0x07u;     /* clear TERR, TCMPL, SUSP */
    spi_dma_active = 1u;
    DMAC_REGS->DMAC_CHCTRLA = DMAC_CHCTRLA_ENABLE_Msk;
}

void spi0_dma_wait(void)
{
    if (spi_dma_active == 0u) {
        return;
    }
    /* Poll until channel leaves busy state */
    while ((DMAC_REGS->DMAC_BUSYCH & (1u << SPI_DMA_CHANNEL)) != 0u) {
    }
    /* Wait for the last byte to fully clock out of the shift register */
    spi0_wait_idle();
    spi_dma_active = 0u;
}

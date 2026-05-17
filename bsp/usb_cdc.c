#include "usb_cdc.h"

#include <stdint.h>
#include <string.h>

#include "../config/board_config.h"
#include "gpio.h"
#include "saml21j18b.h"

#define USB_EP0_SIZE          64u
#define USB_CDC_BULK_SIZE     64u
#define USB_CDC_INTR_SIZE     16u
#define USB_RX_RING_SIZE      512u

#define USB_EP_CTRL           0u
#define USB_EP_CDC_INTR       1u
#define USB_EP_CDC_DATA       2u

#define USB_EP_TYPE_DISABLED  0u
#define USB_EP_TYPE_CONTROL   1u
#define USB_EP_TYPE_ISO       2u
#define USB_EP_TYPE_BULK      3u
#define USB_EP_TYPE_INTERRUPT 4u

#define USB_EP_SIZE_8         0u
#define USB_EP_SIZE_16        1u
#define USB_EP_SIZE_32        2u
#define USB_EP_SIZE_64        3u

#define USB_DIR_OUT           0x00u
#define USB_DIR_IN            0x80u
#define USB_REQ_GET_STATUS    0x00u
#define USB_REQ_CLEAR_FEATURE 0x01u
#define USB_REQ_SET_ADDRESS   0x05u
#define USB_REQ_GET_DESC      0x06u
#define USB_REQ_GET_CONFIG    0x08u
#define USB_REQ_SET_CONFIG    0x09u
#define USB_REQ_GET_INTERFACE 0x0Au
#define USB_REQ_SET_INTERFACE 0x0Bu

#define USB_DESC_DEVICE       0x01u
#define USB_DESC_CONFIG       0x02u
#define USB_DESC_STRING       0x03u

#define CDC_REQ_SET_LINE_CODING        0x20u
#define CDC_REQ_GET_LINE_CODING        0x21u
#define CDC_REQ_SET_CONTROL_LINE_STATE 0x22u

#define PORT_PMUX_FUNC_G      6u

typedef struct {
    uint8_t bmRequestType;
    uint8_t bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} usb_setup_packet_t;

static usb_descriptor_registers_t usb_descriptor_table[USB_DEVICE_ENDPOINT_NUMBER]
    __attribute__((aligned(16)));

static uint8_t ep0_setup_buf[USB_EP0_SIZE] __attribute__((aligned(4)));
static uint8_t ep0_data_buf[USB_EP0_SIZE] __attribute__((aligned(4)));
static uint8_t cdc_out_buf[USB_CDC_BULK_SIZE] __attribute__((aligned(4)));
static uint8_t cdc_in_buf[USB_CDC_BULK_SIZE] __attribute__((aligned(4)));
static uint8_t cdc_intr_buf[USB_CDC_INTR_SIZE] __attribute__((aligned(4)));

static volatile uint8_t rx_ring[USB_RX_RING_SIZE];
static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;
static volatile uint32_t rx_byte_counter;

static volatile uint8_t usb_is_configured;
static volatile uint8_t cdc_tx_busy;
static volatile uint8_t pending_address;
static volatile uint8_t pending_address_valid;
static volatile uint8_t ep0_out_line_coding;
volatile uint32_t usb_cdc_dbg_eorst_count;
volatile uint32_t usb_cdc_dbg_setup_count;
volatile uint32_t usb_cdc_dbg_sof_count;
volatile uint32_t usb_cdc_dbg_wakeup_count;
volatile uint16_t usb_cdc_dbg_last_intflag;
volatile uint8_t usb_cdc_dbg_last_status;
static const uint8_t *ep0_in_data;
static uint16_t ep0_in_remaining;

static uint8_t line_coding[7] = {
    0x00u, 0xC2u, 0x01u, 0x00u, /* 115200 */
    0x00u,                         /* 1 stop bit */
    0x00u,                         /* no parity */
    0x08u                          /* 8 data bits */
};

static const uint8_t device_descriptor[] = {
    18u, 0x01u, 0x00u, 0x02u, 0xEFu, 0x02u, 0x01u, USB_EP0_SIZE,
    0xD8u, 0x04u, 0x21u, 0x00u, 0x00u, 0x01u, 1u, 2u, 3u, 1u
};

static const uint8_t config_descriptor[] = {
    9u, 0x02u, 75u, 0x00u, 2u, 1u, 0u, 0x80u, 50u,
    8u, 0x0Bu, 0u, 2u, 0x02u, 0x02u, 0x01u, 0u,
    9u, 0x04u, 0u, 0u, 1u, 0x02u, 0x02u, 0x01u, 0u,
    5u, 0x24u, 0x00u, 0x10u, 0x01u,
    5u, 0x24u, 0x01u, 0x00u, 1u,
    4u, 0x24u, 0x02u, 0x02u,
    5u, 0x24u, 0x06u, 0u, 1u,
    7u, 0x05u, 0x81u, 0x03u, USB_CDC_INTR_SIZE, 0x00u, 16u,
    9u, 0x04u, 1u, 0u, 2u, 0x0Au, 0x00u, 0x00u, 0u,
    7u, 0x05u, 0x02u, 0x02u, USB_CDC_BULK_SIZE, 0x00u, 0u,
    7u, 0x05u, 0x82u, 0x02u, USB_CDC_BULK_SIZE, 0x00u, 0u
};

static const uint8_t string0_descriptor[] = {
    4u, 0x03u, 0x09u, 0x04u
};

static const uint8_t string1_descriptor[] = {
    20u, 0x03u,
    'S', 0u, 'A', 0u, 'M', 0u, ' ', 0u, 'L', 0u, '2', 0u, '1', 0u, ' ', 0u, 'X', 0u
};

static const uint8_t string2_descriptor[] = {
    22u, 0x03u,
    'T', 0u, 'a', 0u, 'r', 0u, 'g', 0u, 'e', 0u, 't', 0u,
    ' ', 0u, 'C', 0u, 'D', 0u, 'C', 0u
};

static const uint8_t string3_descriptor[] = {
    18u, 0x03u,
    '0', 0u, '0', 0u, '0', 0u, '0', 0u, '0', 0u, '0', 0u, '0', 0u, '1', 0u
};

static int usb_wait_sync(uint32_t mask)
{
    uint32_t guard = 1000000u;

    while ((USB_REGS->DEVICE.USB_SYNCBUSY & mask) != 0u) {
        if (guard-- == 0u) {
            return 0;
        }
    }
    return 1;
}

static int wait_osc_status(uint32_t mask)
{
    uint32_t guard = 1000000u;

    while ((OSCCTRL_REGS->OSCCTRL_STATUS & mask) == 0u) {
        if (guard-- == 0u) {
            return 0;
        }
    }
    return 1;
}

static int wait_gclk_sync(uint32_t mask)
{
    uint32_t guard = 1000000u;

    while ((GCLK_REGS->GCLK_SYNCBUSY & mask) != 0u) {
        if (guard-- == 0u) {
            return 0;
        }
    }
    return 1;
}

static void usb_configure_pins(void)
{
    PORT_REGS->GROUP[TARGET_USB_PORT_GROUP].PORT_OUTCLR = 1u << TARGET_USB_VBUS_PIN;
    PORT_REGS->GROUP[TARGET_USB_PORT_GROUP].PORT_PINCFG[TARGET_USB_VBUS_PIN] =
        PORT_PINCFG_INEN_Msk | PORT_PINCFG_PULLEN_Msk;
    PORT_REGS->GROUP[TARGET_USB_PORT_GROUP].PORT_PINCFG[TARGET_USB_DM_PIN] = PORT_PINCFG_PMUXEN_Msk;
    PORT_REGS->GROUP[TARGET_USB_PORT_GROUP].PORT_PINCFG[TARGET_USB_DP_PIN] = PORT_PINCFG_PMUXEN_Msk;
    PORT_REGS->GROUP[TARGET_USB_PORT_GROUP].PORT_PMUX[TARGET_USB_DM_PIN / 2u] =
        (uint8_t)((PORT_PMUX_FUNC_G << PORT_PMUX_PMUXE_Pos) |
                  (PORT_PMUX_FUNC_G << PORT_PMUX_PMUXO_Pos));
}

static int usb_configure_clock(void)
{
    NVMCTRL_REGS->NVMCTRL_CTRLB = NVMCTRL_CTRLB_RWS(3u);

    PM_REGS->PM_STDBYCFG = 0u;
    PM_REGS->PM_INTFLAG = PM_INTFLAG_PLRDY_Msk;
    if ((PM_REGS->PM_PLCFG & PM_PLCFG_PLSEL_Msk) != PM_PLCFG_PLSEL_PL2) {
        uint32_t guard = 1000000u;

        PM_REGS->PM_PLCFG = PM_PLCFG_PLSEL_PL2;
        while ((PM_REGS->PM_INTFLAG & PM_INTFLAG_PLRDY_Msk) == 0u) {
            if (guard-- == 0u) {
                return 0;
            }
        }
    }

    MCLK_REGS->MCLK_AHBMASK |= MCLK_AHBMASK_USB_Msk;
    MCLK_REGS->MCLK_APBAMASK |= MCLK_APBAMASK_OSCCTRL_Msk | MCLK_APBAMASK_OSC32KCTRL_Msk;
    MCLK_REGS->MCLK_APBBMASK |= MCLK_APBBMASK_USB_Msk;

    OSCCTRL_REGS->OSCCTRL_DFLLCTRL = 0u;
    if (wait_osc_status(OSCCTRL_STATUS_DFLLRDY_Msk) == 0) {
        return 0;
    }

    OSCCTRL_REGS->OSCCTRL_DFLLVAL =
        OSCCTRL_DFLLVAL_COARSE(((*(uint32_t *)0x00806020u) >> 26u) & 0x3fu) |
        OSCCTRL_DFLLVAL_FINE(512u);
    if (wait_osc_status(OSCCTRL_STATUS_DFLLRDY_Msk) == 0) {
        return 0;
    }

    OSCCTRL_REGS->OSCCTRL_DFLLMUL = 
        OSCCTRL_DFLLMUL_CSTEP(1u) | 
        OSCCTRL_DFLLMUL_FSTEP(1u) | 
        OSCCTRL_DFLLMUL_MUL(48000u);
    if (wait_osc_status(OSCCTRL_STATUS_DFLLRDY_Msk) == 0) {
        return 0;
    }

    OSCCTRL_REGS->OSCCTRL_DFLLCTRL = 
        OSCCTRL_DFLLCTRL_ENABLE_Msk | 
        OSCCTRL_DFLLCTRL_USBCRM_Msk | 
        OSCCTRL_DFLLCTRL_CCDIS_Msk;
    if (wait_osc_status(OSCCTRL_STATUS_DFLLRDY_Msk) == 0) {
        return 0;
    }

    GCLK_REGS->GCLK_GENCTRL[0] =
        GCLK_GENCTRL_DIV(1u) |
        GCLK_GENCTRL_SRC(7u) |
        GCLK_GENCTRL_GENEN_Msk;
    if (wait_gclk_sync(GCLK_SYNCBUSY_GENCTRL0_Msk) == 0) {
        return 0;
    }

    GCLK_REGS->GCLK_PCHCTRL[USB_GCLK_ID] =
        GCLK_PCHCTRL_GEN_GCLK0 | GCLK_PCHCTRL_CHEN_Msk;
    if ((GCLK_REGS->GCLK_PCHCTRL[USB_GCLK_ID] & GCLK_PCHCTRL_CHEN_Msk) == 0u) {
        return 0;
    }

    return 1;
}

static uint16_t usb_read_pad_calibration(void)
{
    uint32_t fuse = OTP5_FUSES_REGS->FUSES_OTP5_WORD_0;
    uint8_t transn = (uint8_t)((fuse & FUSES_OTP5_WORD_0_USB_TRANSN_Msk) >>
                               FUSES_OTP5_WORD_0_USB_TRANSN_Pos);
    uint8_t transp = (uint8_t)((fuse & FUSES_OTP5_WORD_0_USB_TRANSP_Msk) >>
                               FUSES_OTP5_WORD_0_USB_TRANSP_Pos);
    uint8_t trim = (uint8_t)((fuse & FUSES_OTP5_WORD_0_USB_TRIM_Msk) >>
                             FUSES_OTP5_WORD_0_USB_TRIM_Pos);

    if (transn == 0x1fu) {
        transn = 5u;
    }
    if (transp == 0x1fu) {
        transp = 29u;
    }
    if (trim == 0x07u) {
        trim = 3u;
    }

    return (uint16_t)(USB_PADCAL_TRANSN(transn) |
                      USB_PADCAL_TRANSP(transp) |
                      USB_PADCAL_TRIM(trim));
}

static void usb_desc_clear(void)
{
    memset((void *)usb_descriptor_table, 0, sizeof(usb_descriptor_table));
}

static void ep0_arm_setup(void)
{
    usb_descriptor_table[USB_EP_CTRL].DEVICE.DEVICE_DESC_BANK[0].USB_ADDR = (uint32_t)ep0_setup_buf;
    usb_descriptor_table[USB_EP_CTRL].DEVICE.DEVICE_DESC_BANK[0].USB_PCKSIZE =
        USB_DEVICE_PCKSIZE_SIZE(USB_EP_SIZE_64) |
        USB_DEVICE_PCKSIZE_MULTI_PACKET_SIZE(USB_EP0_SIZE);
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPSTATUSCLR =
        USB_DEVICE_EPSTATUSCLR_BK0RDY_Msk;
}

static void ep0_send_next(void)
{
    uint16_t length = ep0_in_remaining;

    if (length > USB_EP0_SIZE) {
        length = USB_EP0_SIZE;
    }
    if ((ep0_in_data != 0) && (length != 0u)) {
        memcpy(ep0_data_buf, ep0_in_data, length);
        ep0_in_data = &ep0_in_data[length];
    }
    ep0_in_remaining = (uint16_t)(ep0_in_remaining - length);

    usb_descriptor_table[USB_EP_CTRL].DEVICE.DEVICE_DESC_BANK[1].USB_ADDR = (uint32_t)ep0_data_buf;
    usb_descriptor_table[USB_EP_CTRL].DEVICE.DEVICE_DESC_BANK[1].USB_PCKSIZE =
        USB_DEVICE_PCKSIZE_SIZE(USB_EP_SIZE_64) |
        USB_DEVICE_PCKSIZE_BYTE_COUNT(length);
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPSTATUSSET =
        USB_DEVICE_EPSTATUSSET_BK1RDY_Msk;
}

static void ep0_send(const uint8_t *data, uint16_t length)
{
    ep0_in_data = data;
    ep0_in_remaining = length;
    ep0_send_next();
}

static void ep0_stall(void)
{
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPSTATUSSET =
        USB_DEVICE_EPSTATUSSET_STALLRQ0_Msk |
        USB_DEVICE_EPSTATUSSET_STALLRQ1_Msk;
}

static void cdc_rx_ring_push(uint8_t data)
{
    uint16_t next = (uint16_t)((rx_head + 1u) % USB_RX_RING_SIZE);

    if (next != rx_tail) {
        rx_ring[rx_head] = data;
        rx_head = next;
        rx_byte_counter++;
        gpio_toggle(LED0_PORT_GROUP, LED0_MASK);
    }
}

static void cdc_arm_out(void)
{
    usb_descriptor_table[USB_EP_CDC_DATA].DEVICE.DEVICE_DESC_BANK[0].USB_ADDR = (uint32_t)cdc_out_buf;
    usb_descriptor_table[USB_EP_CDC_DATA].DEVICE.DEVICE_DESC_BANK[0].USB_PCKSIZE =
        USB_DEVICE_PCKSIZE_SIZE(USB_EP_SIZE_64) |
        USB_DEVICE_PCKSIZE_MULTI_PACKET_SIZE(USB_CDC_BULK_SIZE);
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPSTATUSCLR =
        USB_DEVICE_EPSTATUSCLR_BK0RDY_Msk;
}

static void usb_configure_ep0(void)
{
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPCFG =
        USB_DEVICE_EPCFG_EPTYPE0(USB_EP_TYPE_CONTROL) |
        USB_DEVICE_EPCFG_EPTYPE1(USB_EP_TYPE_CONTROL);
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPINTENSET =
        USB_DEVICE_EPINTENSET_RXSTP_Msk |
        USB_DEVICE_EPINTENSET_TRCPT0_Msk |
        USB_DEVICE_EPINTENSET_TRCPT1_Msk;
    ep0_arm_setup();
}

static void usb_configure_cdc_endpoints(void)
{
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_INTR].USB_EPCFG =
        USB_DEVICE_EPCFG_EPTYPE1(USB_EP_TYPE_INTERRUPT);
    usb_descriptor_table[USB_EP_CDC_INTR].DEVICE.DEVICE_DESC_BANK[1].USB_ADDR =
        (uint32_t)cdc_intr_buf;
    usb_descriptor_table[USB_EP_CDC_INTR].DEVICE.DEVICE_DESC_BANK[1].USB_PCKSIZE =
        USB_DEVICE_PCKSIZE_SIZE(USB_EP_SIZE_16);

    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPCFG =
        USB_DEVICE_EPCFG_EPTYPE0(USB_EP_TYPE_BULK) |
        USB_DEVICE_EPCFG_EPTYPE1(USB_EP_TYPE_BULK);
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPINTENSET =
        USB_DEVICE_EPINTENSET_TRCPT0_Msk |
        USB_DEVICE_EPINTENSET_TRCPT1_Msk;
    cdc_arm_out();
    cdc_tx_busy = 0u;
}

static void usb_reset_state(void)
{
    usb_is_configured = 0u;
    cdc_tx_busy = 0u;
    pending_address = 0u;
    pending_address_valid = 0u;
    ep0_out_line_coding = 0u;
    ep0_in_data = 0;
    ep0_in_remaining = 0u;
    rx_head = 0u;
    rx_tail = 0u;
    usb_desc_clear();
    USB_REGS->DEVICE.USB_DADD = 0u;
    usb_configure_ep0();
}

static void send_descriptor(const uint8_t *descriptor, uint16_t descriptor_length, uint16_t request_length)
{
    if (descriptor_length > request_length) {
        descriptor_length = request_length;
    }
    ep0_send(descriptor, descriptor_length);
}

static void handle_get_descriptor(uint16_t value, uint16_t length)
{
    uint8_t type = (uint8_t)(value >> 8u);
    uint8_t index = (uint8_t)value;

    switch (type) {
    case USB_DESC_DEVICE:
        send_descriptor(device_descriptor, sizeof(device_descriptor), length);
        break;
    case USB_DESC_CONFIG:
        send_descriptor(config_descriptor, sizeof(config_descriptor), length);
        break;
    case USB_DESC_STRING:
        if (index == 0u) {
            send_descriptor(string0_descriptor, sizeof(string0_descriptor), length);
        } else if (index == 1u) {
            send_descriptor(string1_descriptor, sizeof(string1_descriptor), length);
        } else if (index == 2u) {
            send_descriptor(string2_descriptor, sizeof(string2_descriptor), length);
        } else if (index == 3u) {
            send_descriptor(string3_descriptor, sizeof(string3_descriptor), length);
        } else {
            ep0_stall();
        }
        break;
    default:
        ep0_stall();
        break;
    }
}

static void ep0_handle_setup(void)
{
    usb_setup_packet_t setup;
    uint8_t status[2] = { 0u, 0u };

    memcpy(&setup, ep0_setup_buf, sizeof(setup));
    USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPINTFLAG =
        USB_DEVICE_EPINTFLAG_RXSTP_Msk;
    ep0_arm_setup();

    if ((setup.bmRequestType & 0x60u) == 0x00u) {
        switch (setup.bRequest) {
        case USB_REQ_GET_DESC:
            handle_get_descriptor(setup.wValue, setup.wLength);
            break;
        case USB_REQ_SET_ADDRESS:
            pending_address = (uint8_t)(setup.wValue & 0x7Fu);
            pending_address_valid = 1u;
            ep0_send(0, 0u);
            break;
        case USB_REQ_SET_CONFIG:
            if ((setup.wValue & 0xFFu) == 1u) {
                usb_is_configured = 1u;
                usb_configure_cdc_endpoints();
                ep0_send(0, 0u);
            } else if ((setup.wValue & 0xFFu) == 0u) {
                usb_is_configured = 0u;
                ep0_send(0, 0u);
            } else {
                ep0_stall();
            }
            break;
        case USB_REQ_GET_CONFIG:
            status[0] = usb_is_configured ? 1u : 0u;
            ep0_send(status, 1u);
            break;
        case USB_REQ_GET_STATUS:
            ep0_send(status, 2u);
            break;
        case USB_REQ_GET_INTERFACE:
            ep0_send(status, 1u);
            break;
        case USB_REQ_SET_INTERFACE:
            ep0_send(0, 0u);
            break;
        case USB_REQ_CLEAR_FEATURE:
            ep0_send(0, 0u);
            break;
        default:
            ep0_stall();
            break;
        }
    } else if ((setup.bmRequestType & 0x60u) == 0x20u) {
        switch (setup.bRequest) {
        case CDC_REQ_SET_LINE_CODING:
            ep0_out_line_coding = 1u;
            usb_descriptor_table[USB_EP_CTRL].DEVICE.DEVICE_DESC_BANK[0].USB_ADDR = (uint32_t)ep0_data_buf;
            usb_descriptor_table[USB_EP_CTRL].DEVICE.DEVICE_DESC_BANK[0].USB_PCKSIZE =
                USB_DEVICE_PCKSIZE_SIZE(USB_EP_SIZE_64) |
                USB_DEVICE_PCKSIZE_MULTI_PACKET_SIZE(USB_EP0_SIZE);
            USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPSTATUSCLR =
                USB_DEVICE_EPSTATUSCLR_BK0RDY_Msk;
            break;
        case CDC_REQ_GET_LINE_CODING:
            ep0_send(line_coding, 7u);
            break;
        case CDC_REQ_SET_CONTROL_LINE_STATE:
            ep0_send(0, 0u);
            break;
        default:
            ep0_stall();
            break;
        }
    } else {
        ep0_stall();
    }
}

static void handle_ep0_transfer(void)
{
    uint8_t flags = USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPINTFLAG;

    if ((flags & USB_DEVICE_EPINTFLAG_TRCPT0_Msk) != 0u) {
        USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPINTFLAG =
            USB_DEVICE_EPINTFLAG_TRCPT0_Msk;
        if (ep0_out_line_coding != 0u) {
            memcpy(line_coding, ep0_data_buf, 7u);
            ep0_out_line_coding = 0u;
            ep0_send(0, 0u);
        }
        ep0_arm_setup();
    }

    if ((flags & USB_DEVICE_EPINTFLAG_TRCPT1_Msk) != 0u) {
        USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPINTFLAG =
            USB_DEVICE_EPINTFLAG_TRCPT1_Msk;
        if (ep0_in_remaining != 0u) {
            ep0_send_next();
        } else if (pending_address_valid != 0u) {
            USB_REGS->DEVICE.USB_DADD =
                USB_DEVICE_DADD_ADDEN_Msk |
                USB_DEVICE_DADD_DADD(pending_address);
            pending_address_valid = 0u;
        }
    }
}

static void handle_cdc_data_transfer(void)
{
    uint8_t flags = USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPINTFLAG;

    if ((flags & USB_DEVICE_EPINTFLAG_TRCPT0_Msk) != 0u) {
        uint16_t count;
        uint16_t i;

        USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPINTFLAG =
            USB_DEVICE_EPINTFLAG_TRCPT0_Msk;
        count = (uint16_t)(usb_descriptor_table[USB_EP_CDC_DATA]
                               .DEVICE.DEVICE_DESC_BANK[0].USB_PCKSIZE &
                           USB_DEVICE_PCKSIZE_BYTE_COUNT_Msk);
        for (i = 0u; i < count; i++) {
            cdc_rx_ring_push(cdc_out_buf[i]);
        }
        cdc_arm_out();
    }

    if ((flags & USB_DEVICE_EPINTFLAG_TRCPT1_Msk) != 0u) {
        USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPINTFLAG =
            USB_DEVICE_EPINTFLAG_TRCPT1_Msk;
        cdc_tx_busy = 0u;
    }
}

void USB_Handler(void)
{
    uint16_t flags = USB_REGS->DEVICE.USB_INTFLAG;
    uint16_t ep_summary;

    usb_cdc_dbg_last_intflag = flags;
    usb_cdc_dbg_last_status = USB_REGS->DEVICE.USB_STATUS;

    if ((flags & USB_DEVICE_INTFLAG_EORST_Msk) != 0u) {
        usb_cdc_dbg_eorst_count++;
        USB_REGS->DEVICE.USB_INTFLAG = USB_DEVICE_INTFLAG_EORST_Msk;
        usb_reset_state();
    }
    if ((flags & USB_DEVICE_INTFLAG_SOF_Msk) != 0u) {
        usb_cdc_dbg_sof_count++;
        USB_REGS->DEVICE.USB_INTFLAG = USB_DEVICE_INTFLAG_SOF_Msk;
    }
    if ((flags & USB_DEVICE_INTFLAG_WAKEUP_Msk) != 0u) {
        usb_cdc_dbg_wakeup_count++;
        USB_REGS->DEVICE.USB_INTFLAG = USB_DEVICE_INTFLAG_WAKEUP_Msk;
    }
    if ((flags & USB_DEVICE_INTFLAG_SUSPEND_Msk) != 0u) {
        USB_REGS->DEVICE.USB_INTFLAG = USB_DEVICE_INTFLAG_SUSPEND_Msk;
    }
    if ((flags & USB_DEVICE_INTFLAG_RAMACER_Msk) != 0u) {
        USB_REGS->DEVICE.USB_INTFLAG = USB_DEVICE_INTFLAG_RAMACER_Msk;
    }

    ep_summary = USB_REGS->DEVICE.USB_EPINTSMRY;
    if ((ep_summary & (1u << USB_EP_CTRL)) != 0u) {
        if ((USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CTRL].USB_EPINTFLAG &
             USB_DEVICE_EPINTFLAG_RXSTP_Msk) != 0u) {
            usb_cdc_dbg_setup_count++;
            ep0_handle_setup();
        }
        handle_ep0_transfer();
    }
    if ((ep_summary & (1u << USB_EP_CDC_DATA)) != 0u) {
        handle_cdc_data_transfer();
    }
}

void usb_cdc_init(void)
{
    if (usb_configure_clock() == 0) {
        return;
    }
    usb_configure_pins();
    usb_desc_clear();

    USB_REGS->DEVICE.USB_CTRLA = USB_CTRLA_SWRST_Msk;
    if (usb_wait_sync(USB_SYNCBUSY_SWRST_Msk) == 0) {
        return;
    }

    USB_REGS->DEVICE.USB_DESCADD = (uint32_t)usb_descriptor_table;
    USB_REGS->DEVICE.USB_QOSCTRL = USB_QOSCTRL_DQOS(2u) | USB_QOSCTRL_CQOS(2u);
    USB_REGS->DEVICE.USB_PADCAL = usb_read_pad_calibration();
    USB_REGS->DEVICE.USB_CTRLB =
        USB_DEVICE_CTRLB_DETACH_Msk |
        USB_DEVICE_CTRLB_SPDCONF_FS;
    USB_REGS->DEVICE.USB_INTFLAG = USB_DEVICE_INTFLAG_Msk;
    USB_REGS->DEVICE.USB_INTENSET =
        USB_DEVICE_INTENSET_EORST_Msk |
        USB_DEVICE_INTENSET_SOF_Msk |
        USB_DEVICE_INTENSET_WAKEUP_Msk;
    USB_REGS->DEVICE.USB_CTRLA =
        USB_CTRLA_MODE_DEVICE |
        USB_CTRLA_RUNSTDBY_Msk |
        USB_CTRLA_ENABLE_Msk;
    if (usb_wait_sync(USB_SYNCBUSY_ENABLE_Msk) == 0) {
        return;
    }

    NVIC_ClearPendingIRQ(USB_IRQn);
    NVIC_EnableIRQ(USB_IRQn);

    USB_REGS->DEVICE.USB_CTRLB &= (uint16_t)~USB_DEVICE_CTRLB_DETACH_Msk;
}

int usb_cdc_read_byte(uint8_t *data)
{
    if (rx_head == rx_tail) {
        return 0;
    }

    *data = rx_ring[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1u) % USB_RX_RING_SIZE);
    return 1;
}

void usb_cdc_write(const uint8_t *data, uint16_t length)
{
    uint16_t offset = 0u;

    if ((usb_is_configured == 0u) || (data == 0)) {
        return;
    }

    while (offset < length) {
        uint16_t chunk = (uint16_t)(length - offset);
        uint32_t guard = 1000000u;

        if (chunk > USB_CDC_BULK_SIZE) {
            chunk = USB_CDC_BULK_SIZE;
        }
        while ((cdc_tx_busy != 0u) && (guard-- != 0u)) {
        }
        if (cdc_tx_busy != 0u) {
            return;
        }

        memcpy(cdc_in_buf, &data[offset], chunk);
        cdc_tx_busy = 1u;
        usb_descriptor_table[USB_EP_CDC_DATA].DEVICE.DEVICE_DESC_BANK[1].USB_ADDR =
            (uint32_t)cdc_in_buf;
        usb_descriptor_table[USB_EP_CDC_DATA].DEVICE.DEVICE_DESC_BANK[1].USB_PCKSIZE =
            USB_DEVICE_PCKSIZE_SIZE(USB_EP_SIZE_64) |
            USB_DEVICE_PCKSIZE_BYTE_COUNT(chunk);
        USB_REGS->DEVICE.DEVICE_ENDPOINT[USB_EP_CDC_DATA].USB_EPSTATUSSET =
            USB_DEVICE_EPSTATUSSET_BK1RDY_Msk;
        offset = (uint16_t)(offset + chunk);
    }
}

int usb_cdc_configured(void)
{
    return usb_is_configured != 0u;
}

uint32_t usb_cdc_rx_byte_count(void)
{
    return rx_byte_counter;
}

uint8_t usb_cdc_vbus_present(void)
{
    return (PORT_REGS->GROUP[TARGET_USB_PORT_GROUP].PORT_IN & (1u << TARGET_USB_VBUS_PIN)) != 0u;
}

uint32_t usb_cdc_debug_eorst_count(void)
{
    return usb_cdc_dbg_eorst_count;
}

uint32_t usb_cdc_debug_setup_count(void)
{
    return usb_cdc_dbg_setup_count;
}

uint32_t usb_cdc_debug_sof_count(void)
{
    return usb_cdc_dbg_sof_count;
}

uint32_t usb_cdc_debug_wakeup_count(void)
{
    return usb_cdc_dbg_wakeup_count;
}

uint16_t usb_cdc_debug_last_intflag(void)
{
    return usb_cdc_dbg_last_intflag;
}

uint8_t usb_cdc_debug_last_status(void)
{
    return usb_cdc_dbg_last_status;
}

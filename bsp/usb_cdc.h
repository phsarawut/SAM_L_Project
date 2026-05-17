#ifndef USB_CDC_H
#define USB_CDC_H

#include <stdint.h>

void usb_cdc_init(void);
int usb_cdc_read_byte(uint8_t *data);
void usb_cdc_write(const uint8_t *data, uint16_t length);
int usb_cdc_configured(void);
uint32_t usb_cdc_rx_byte_count(void);
uint8_t usb_cdc_vbus_present(void);
uint32_t usb_cdc_debug_eorst_count(void);
uint32_t usb_cdc_debug_setup_count(void);
uint32_t usb_cdc_debug_sof_count(void);
uint32_t usb_cdc_debug_wakeup_count(void);
uint16_t usb_cdc_debug_last_intflag(void);
uint8_t usb_cdc_debug_last_status(void);

#endif

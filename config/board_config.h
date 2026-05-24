#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#define CPU_CLOCK_HZ 48000000u

#define LED0_PORT_GROUP 1u
#define LED0_PIN        10u
#define LED0_MASK       (1u << LED0_PIN)

#define LCD_PORT_A      0u
#define LCD_PORT_B      1u
#define LCD_CS_PIN      5u   /* EXT1 pin 15, PA05 */
#define LCD_MOSI_PIN    6u   /* EXT1 pin 16, PA06 */
#define LCD_SCK_PIN     7u   /* EXT1 pin 18, PA07 */
#define LCD_RST_PIN     6u   /* EXT1 pin 5,  PB06 */
#define LCD_DC_PIN      7u   /* EXT1 pin 6,  PB07 */

#define LCD_CS_MASK     (1u << LCD_CS_PIN)
#define LCD_MOSI_MASK   (1u << LCD_MOSI_PIN)
#define LCD_SCK_MASK    (1u << LCD_SCK_PIN)
#define LCD_RST_MASK    (1u << LCD_RST_PIN)
#define LCD_DC_MASK     (1u << LCD_DC_PIN)

#define LCD_WIDTH       320u
#define LCD_HEIGHT      240u
#define LCD_X_OFFSET    0u
#define LCD_Y_OFFSET    0u
#define LCD_MADCTL      0x60u
#define LCD_INVERT_COLORS 1u

#define TARGET_USB_PORT_GROUP 0u
#define TARGET_USB_VBUS_PIN   14u  /* TARGET USB VBUS detect, PA14 */
#define TARGET_USB_DM_PIN     24u  /* TARGET USB D-, PA24 */
#define TARGET_USB_DP_PIN     25u  /* TARGET USB D+, PA25 */

#define RTC_INITIAL_YEAR   26u
#define RTC_INITIAL_MONTH  1u
#define RTC_INITIAL_DAY    1u
#define RTC_INITIAL_HOUR   12u
#define RTC_INITIAL_MINUTE 0u
#define RTC_INITIAL_SECOND 0u

/* EDBG Virtual COM Port — SERCOM3, PA22 (TX) / PA23 (RX), function C.
 * Connect the DEBUG USB port to the Mac; the port appears as /dev/cu.usbmodem*.
 * GCLK0 (48 MHz) is used as the SERCOM3 clock source. */
#define HOST_UART_PORT_GROUP  0u
#define HOST_UART_TX_PIN      22u
#define HOST_UART_RX_PIN      23u
#define HOST_UART_BAUD_RATE   115200u
#define HOST_UART_GCLK_GEN    GCLK_PCHCTRL_GEN_GCLK0

#endif

#include <stdio.h>

#include "app/display_app.h"
#include "app/host_comm.h"
#include "bsp/gpio.h"
#include "bsp/spi.h"
#include "bsp/uart.h"
#include "bsp/usb_cdc.h"
#include "system/rtc_clock.h"
#include "system/timebase.h"

static void print_boot_time(void)
{
    rtc_time_t      t;
    rtc_boot_info_t bi;
    char     reg_line[80];
    char     time_line[72];
    int      len;
    uint32_t stop_at;
    uint32_t next_tx;

    rtc_clock_get_time(&t);
    rtc_clock_get_boot_info(&bi);

    /* One-shot register dump — printed once so the terminal sees it even if
     * it connects mid-repeat-window. */
    len = snprintf(reg_line, sizeof(reg_line),
                   "[boot] CTRLA=%04x CLK=%08x GP0=%08x BBPS=%08x STS=%08x\r\n",
                   (unsigned)bi.ctrla,       (unsigned)bi.clock_raw,
                   (unsigned)bi.gp0,         (unsigned)bi.supc_bbps,
                   (unsigned)bi.supc_status);
    if (len > 0) {
        uart3_write((const uint8_t *)reg_line, (uint16_t)len);
    }

    len = snprintf(time_line, sizeof(time_line),
                   rtc_clock_is_running()
                       ? "[boot] magic=FOUND  RTC preserved  20%02u-%02u-%02u %02u:%02u:%02u\r\n"
                       : "[boot] magic=ABSENT RTC cold start 20%02u-%02u-%02u %02u:%02u:%02u\r\n",
                   (unsigned)t.year, (unsigned)t.month,  (unsigned)t.day,
                   (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
    if (len <= 0) {
        return;
    }

    /* Repeat time line for 5 s so the EDBG VCP has time to enumerate. */
    stop_at = millis() + 5000u;
    next_tx  = millis();
    while (!time_reached(stop_at)) {
        if (time_reached(next_tx)) {
            uart3_write((const uint8_t *)time_line, (uint16_t)len);
            next_tx = millis() + 300u;
        }
    }
}

int main(void)
{
    gpio_init();
    spi0_init();       /* enables DFLL48M; GCLK2 = 48 MHz                */
    usb_cdc_init();    /* usb_configure_clock() switches GCLK0 to 48 MHz */
    timebase_init();   /* SysTick now uses correct 48 MHz CPU clock       */
    rtc_clock_init();  /* XOSC32K — independent of GCLK0                 */
    uart3_init();      /* SERCOM3 on GCLK0, now correctly 48 MHz         */

    print_boot_time();

    while (1) {
        host_comm_task();
        display_app_task();
    }
}

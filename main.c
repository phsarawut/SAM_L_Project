#include "app/display_app.h"
#include "app/host_comm.h"
#include "bsp/gpio.h"
#include "bsp/spi.h"
#include "bsp/usb_cdc.h"
#include "system/rtc_clock.h"
#include "system/timebase.h"

int main(void)
{
    gpio_init();
    timebase_init();
    spi0_init();
    rtc_clock_init();
    usb_cdc_init();

    while (1) {
        host_comm_task();
        display_app_task();
    }
}

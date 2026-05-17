#include "rtc_clock.h"

#include "../config/board_config.h"
#include "../config/rtc_mac_time.h"
#include "saml21j18b.h"

static void rtc_wait_sync(uint32_t mask)
{
    while ((RTC_REGS->MODE2.RTC_SYNCBUSY & mask) != 0u) {
    }
}

static uint32_t rtc_pack_time(const rtc_time_t *time)
{
    return RTC_MODE2_CLOCK_YEAR(time->year) |
           RTC_MODE2_CLOCK_MONTH(time->month) |
           RTC_MODE2_CLOCK_DAY(time->day) |
           RTC_MODE2_CLOCK_HOUR(time->hour) |
           RTC_MODE2_CLOCK_MINUTE(time->minute) |
           RTC_MODE2_CLOCK_SECOND(time->second);
}

void rtc_clock_set_time(const rtc_time_t *time)
{
    rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCK_Msk);
    RTC_REGS->MODE2.RTC_CLOCK = rtc_pack_time(time);
    rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCK_Msk);
}

void rtc_clock_get_time(rtc_time_t *time)
{
    uint32_t clock_value;

    rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCK_Msk);
    clock_value = RTC_REGS->MODE2.RTC_CLOCK;

    time->second = (uint8_t)((clock_value & RTC_MODE2_CLOCK_SECOND_Msk) >> RTC_MODE2_CLOCK_SECOND_Pos);
    time->minute = (uint8_t)((clock_value & RTC_MODE2_CLOCK_MINUTE_Msk) >> RTC_MODE2_CLOCK_MINUTE_Pos);
    time->hour = (uint8_t)((clock_value & RTC_MODE2_CLOCK_HOUR_Msk) >> RTC_MODE2_CLOCK_HOUR_Pos);
    time->day = (uint8_t)((clock_value & RTC_MODE2_CLOCK_DAY_Msk) >> RTC_MODE2_CLOCK_DAY_Pos);
    time->month = (uint8_t)((clock_value & RTC_MODE2_CLOCK_MONTH_Msk) >> RTC_MODE2_CLOCK_MONTH_Pos);
    time->year = (uint8_t)((clock_value & RTC_MODE2_CLOCK_YEAR_Msk) >> RTC_MODE2_CLOCK_YEAR_Pos);
}

void rtc_clock_init(void)
{
    rtc_time_t start_time = {
        .second = RTC_MAC_TIME_SECOND,
        .minute = RTC_MAC_TIME_MINUTE,
        .hour = RTC_MAC_TIME_HOUR,
        .day = RTC_MAC_TIME_DAY,
        .month = RTC_MAC_TIME_MONTH,
        .year = RTC_MAC_TIME_YEAR
    };

    MCLK_REGS->MCLK_APBAMASK |= MCLK_APBAMASK_OSC32KCTRL_Msk | MCLK_APBAMASK_RTC_Msk;

    OSC32KCTRL_REGS->OSC32KCTRL_RTCCTRL = OSC32KCTRL_RTCCTRL_RTCSEL_ULP1K;

    RTC_REGS->MODE2.RTC_CTRLA = RTC_MODE2_CTRLA_SWRST_Msk;
    rtc_wait_sync(RTC_MODE2_SYNCBUSY_SWRST_Msk);

    RTC_REGS->MODE2.RTC_CTRLA =
        RTC_MODE2_CTRLA_MODE_CLOCK |
        RTC_MODE2_CTRLA_PRESCALER_DIV1024 |
        RTC_MODE2_CTRLA_CLOCKSYNC_Msk;
    rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCKSYNC_Msk);

    rtc_clock_set_time(&start_time);

    RTC_REGS->MODE2.RTC_CTRLA |= RTC_MODE2_CTRLA_ENABLE_Msk;
    rtc_wait_sync(RTC_MODE2_SYNCBUSY_ENABLE_Msk);
}

#ifndef RTC_CLOCK_H
#define RTC_CLOCK_H

#include <stdint.h>

/* Minimum plausible year (offset from 2000).  SET_TIME payloads with year
 * below this value are rejected to catch host encoding bugs (e.g. year=5
 * instead of year=26 for 2026). */
#define RTC_YEAR_MIN 24u

typedef struct {
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t month;
    uint8_t year;
} rtc_time_t;

/* Register snapshot captured inside rtc_clock_init() before uart is up.
 * Call rtc_clock_get_boot_info() after uart3_init() to retrieve and log. */
typedef struct {
    uint32_t ctrla;
    uint32_t clock_raw;
    uint32_t gp0;
    uint32_t supc_bbps;
    uint32_t supc_status;
} rtc_boot_info_t;

void rtc_clock_init(void);
void rtc_clock_set_time(const rtc_time_t *time);
void rtc_clock_get_time(rtc_time_t *time);
/* Returns 1 if VBAT preserved the running clock across the last power cycle,
 * 0 if the RTC was freshly initialised from the build-time default. */
int  rtc_clock_is_running(void);
void rtc_clock_get_boot_info(rtc_boot_info_t *out);

#endif

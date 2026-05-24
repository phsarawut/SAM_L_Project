#include "rtc_clock.h"

#include "../config/rtc_mac_time.h"
#include "saml21j18b.h"
#include "timebase.h"

/* Written to RTC_GP[0] after a complete cold init.
 * GP registers are in the BACKUP power domain: they survive VBAT-backed power
 * cycles but reset to 0x00000000 on POR (when VBAT is also absent).
 * Writing the magic only after the RTC is fully running means a brown-out
 * mid-init leaves GP[0] = 0 and forces a clean redo on the next boot. */
#define RTC_BACKUP_MAGIC 0x52444331u

/* Compile-time constant for the full CTRLA value used when the RTC is live.
 * Used in both the cold-start ENABLE step and the warm-boot APB restore so
 * the two writes always agree without a dependency on run-time state.
 *
 * Clock path: XOSC32K (32.768 kHz crystal) → EN1K divider → XOSC1K output
 * (1.024 kHz) → RTC → prescaler DIV1024 → 1 Hz calendar tick.
 * Accuracy: ±20 ppm typical (crystal) vs ±10% (OSCULP32K RC oscillator). */
#define RTC_CTRLA_RUNNING \
    (RTC_MODE2_CTRLA_MODE_CLOCK        | \
     RTC_MODE2_CTRLA_PRESCALER_DIV1024 | \
     RTC_MODE2_CTRLA_CLOCKSYNC_Msk     | \
     RTC_MODE2_CTRLA_ENABLE_Msk)

/* XOSC32K configuration for warm boot: crystal was already oscillating inside
 * the BACKUP domain during SYSRESETREQ.  STARTUP_CYCLE2048 (62.5 ms) is the
 * shortest permitted value; XOSC32KRDY asserts in well under 62.5 ms because
 * the crystal never stopped. */
#define RTC_XOSC32K_WARMBOOT \
    (OSC32KCTRL_XOSC32K_ENABLE_Msk         | \
     OSC32KCTRL_XOSC32K_XTALEN_Msk         | \
     OSC32KCTRL_XOSC32K_EN1K_Msk           | \
     OSC32KCTRL_XOSC32K_RUNSTDBY_Msk       | \
     OSC32KCTRL_XOSC32K_STARTUP_CYCLE2048)

/* XOSC32K configuration for cold start: crystal must stabilise from rest.
 * STARTUP_CYCLE32768 (1000 ms) is a conservative budget for the 12.5 pF
 * watch crystal on the ATSAML21 Xplained Pro board (XIN32=PA00, XOUT32=PA01).
 * RUNSTDBY=1 keeps the crystal running on VBAT in BACKUP mode after VDD loss.
 * ONDEMAND=0 (not set) ensures the oscillator is always on, never gated. */
#define RTC_XOSC32K_COLDBOOT \
    (OSC32KCTRL_XOSC32K_ENABLE_Msk         | \
     OSC32KCTRL_XOSC32K_XTALEN_Msk         | \
     OSC32KCTRL_XOSC32K_EN1K_Msk           | \
     OSC32KCTRL_XOSC32K_RUNSTDBY_Msk       | \
     OSC32KCTRL_XOSC32K_STARTUP_CYCLE32768)

static uint8_t       s_rtc_was_preserved;
static rtc_boot_info_t s_boot_info;

static void rtc_wait_sync(uint32_t mask)
{
    while ((RTC_REGS->MODE2.RTC_SYNCBUSY & mask) != 0u) {
    }
}

static void rtc_wait_xosc32k_ready(void)
{
    while ((OSC32KCTRL_REGS->OSC32KCTRL_STATUS & OSC32KCTRL_STATUS_XOSC32KRDY_Msk) == 0u) {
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
    time->hour   = (uint8_t)((clock_value & RTC_MODE2_CLOCK_HOUR_Msk)   >> RTC_MODE2_CLOCK_HOUR_Pos);
    time->day    = (uint8_t)((clock_value & RTC_MODE2_CLOCK_DAY_Msk)    >> RTC_MODE2_CLOCK_DAY_Pos);
    time->month  = (uint8_t)((clock_value & RTC_MODE2_CLOCK_MONTH_Msk)  >> RTC_MODE2_CLOCK_MONTH_Pos);
    time->year   = (uint8_t)((clock_value & RTC_MODE2_CLOCK_YEAR_Msk)   >> RTC_MODE2_CLOCK_YEAR_Pos);
}

int rtc_clock_is_running(void)
{
    return (int)s_rtc_was_preserved;
}

void rtc_clock_get_boot_info(rtc_boot_info_t *out)
{
    *out = s_boot_info;
}

void rtc_clock_init(void)
{
    /* Always open APB clock gates so the CPU can reach backup-domain registers. */
    MCLK_REGS->MCLK_APBAMASK |= MCLK_APBAMASK_OSC32KCTRL_Msk |
                                  MCLK_APBAMASK_RTC_Msk         |
                                  MCLK_APBAMASK_SUPC_Msk;

    /* GP[0] is the sole preservation guard.
     *
     * We intentionally do NOT check CTRLA.ENABLE: on SAML21, reading CTRLA
     * returns the APB-side shadow register, which is reset to 0x0000 by every
     * SYSRESETREQ even though the BACKUP domain (and the RTC clock domain
     * that holds the real ENABLE bit) is fully preserved across resets.
     * The magic value alone is sufficient: it is 32-bit, written only after
     * a complete successful init, and cleared to 0 only on POR. */
    if (RTC_REGS->MODE2.RTC_GP[0] == RTC_BACKUP_MAGIC) {
        /* Warm boot: XOSC32K crystal was running in the BACKUP domain and
         * the RTC was ticking the whole time VDD was absent.
         *
         * OSC32KCTRL registers are in the BACKUP domain and are preserved
         * across SYSRESETREQ, but re-writing them with the same values
         * restores any APB shadow state that the reset may have cleared.
         *
         * STARTUP_CYCLE2048 (62.5 ms) is used here instead of CYCLE32768:
         * the crystal was already oscillating so XOSC32KRDY asserts in
         * microseconds, not a full second. */
        OSC32KCTRL_REGS->OSC32KCTRL_XOSC32K = RTC_XOSC32K_WARMBOOT;
        rtc_wait_xosc32k_ready();

        /* Restore RTCCTRL APB view.  The reset value of RTCCTRL is 0 (ULP1K);
         * the actual RTC clock mux in the BACKUP domain was never changed
         * (still XOSC1K), so this write only updates the APB shadow. */
        OSC32KCTRL_REGS->OSC32KCTRL_RTCCTRL = OSC32KCTRL_RTCCTRL_RTCSEL_XOSC1K;

        /* Restore RTC CTRLA APB shadow — resets to 0x0000 on SYSRESETREQ
         * (CLOCKSYNC=0, all fields zero in APB view).  Without restoring
         * CLOCKSYNC=1, reads of RTC_CLOCK never trigger on-demand
         * synchronisation — the APB shadow stays frozen and the display
         * never advances.
         *
         * Safety: PRESCALER is NOT being changed — the RTC domain already
         * holds DIV1024 (written at cold init and preserved by VBAT). */
        RTC_REGS->MODE2.RTC_CTRLA = RTC_CTRLA_RUNNING;

        /* Sanity-check the preserved CLOCK value.  If the year is below
         * RTC_YEAR_MIN the preserved time is implausible — most likely the
         * host sent a malformed SET_TIME (e.g. year=5 for 2005) and that
         * bad value was kept alive by VBAT.  Fall through to cold init so
         * the RTC is reset to the build-time default. */
        {
            uint32_t clock_val;
            uint8_t  year;

            rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCK_Msk);
            clock_val = RTC_REGS->MODE2.RTC_CLOCK;
            year = (uint8_t)((clock_val & RTC_MODE2_CLOCK_YEAR_Msk) >>
                             RTC_MODE2_CLOCK_YEAR_Pos);

            if (year >= RTC_YEAR_MIN) {
                s_rtc_was_preserved = 1u;
                s_boot_info.ctrla       = (uint32_t)RTC_REGS->MODE2.RTC_CTRLA;
                s_boot_info.clock_raw   = clock_val;
                s_boot_info.gp0         = RTC_REGS->MODE2.RTC_GP[0];
                s_boot_info.supc_bbps   = SUPC_REGS->SUPC_BBPS;
                s_boot_info.supc_status = SUPC_REGS->SUPC_STATUS;
                return;
            }
            /* Year is implausible — fall through to cold start. */
        }
    }

    s_rtc_was_preserved = 0u;

    /* First power-up, backup battery depleted, or preserved clock was
     * corrupt: start the RTC from the build-time default timestamp.
     *
     * Configure SUPC_BBPS first so the BACKUP domain switches to VBAT
     * as soon as VDD is removed after this init completes.
     *
     * CONF=APWS (Automatic Power Switch): SUPC hardware detects VDD
     *   loss and transfers the BACKUP domain to the coin cell automatically.
     *
     * WAKEEN=1: when VDD returns and APWS switches back from VBAT to
     *   main supply, the SUPC generates a wake/reset event so the MCU
     *   restarts automatically.  Without WAKEEN, the MCU stays in the
     *   BACKUP-mode suspended state when VDD returns — it does not start
     *   until the user presses the physical reset button. */
    SUPC_REGS->SUPC_BBPS = SUPC_BBPS_CONF_APWS | SUPC_BBPS_WAKEEN_Msk;

    /* Enable the external 32.768 kHz crystal oscillator (XOSC32K).
     *
     * Crystal source: 32.768 kHz crystal on ATSAML21 Xplained Pro board,
     * connected to XIN32 (PA00) and XOUT32 (PA01).
     *
     * Accuracy: ±20 ppm typical at 25°C (crystal) versus ±10% worst-case
     * (OSCULP32K RC oscillator) — roughly 1000× better.
     *   OSCULP32K: up to ~72 sec/hour drift (worst case)
     *   XOSC32K:   ~1.7 sec/day drift (±20 ppm)
     *
     * RUNSTDBY=1 is mandatory: it keeps the crystal oscillator running in
     * BACKUP mode on VBAT after VDD is removed, allowing the RTC calendar
     * to continue ticking across power cycles.
     *
     * STARTUP_CYCLE32768 (1000 ms) blocks here on first cold start.
     * Subsequent warm boots use CYCLE2048 (62.5 ms) instead. */
    OSC32KCTRL_REGS->OSC32KCTRL_XOSC32K = RTC_XOSC32K_COLDBOOT;
    rtc_wait_xosc32k_ready();  /* ~1000 ms on first cold start */

    /* Route XOSC32K 1.024 kHz divided output to the RTC clock input.
     * XOSC1K = XOSC32K (32.768 kHz) / 32 = 1.024 kHz.
     * Prescaler DIV1024 then divides to exactly 1.000 Hz for the calendar. */
    OSC32KCTRL_REGS->OSC32KCTRL_RTCCTRL = OSC32KCTRL_RTCCTRL_RTCSEL_XOSC1K;

    RTC_REGS->MODE2.RTC_CTRLA = RTC_MODE2_CTRLA_SWRST_Msk;
    rtc_wait_sync(RTC_MODE2_SYNCBUSY_SWRST_Msk);

    /* Two-step CTRLA write — required by SAML21 datasheet rule:
     * "PRESCALER can only be changed when ENABLE=0."
     *
     * Writing PRESCALER and ENABLE together in one word silently discards
     * the prescaler setting; the counter then ticks at the raw 1.024 kHz
     * source rate and calendar seconds never accumulate (clock appears
     * frozen).
     *
     * Step 1: configure MODE, PRESCALER, and CLOCKSYNC while ENABLE=0.
     * Do NOT poll SYNCBUSY here — reading it while a CTRLA write is
     * in-flight refreshes the APB shadow from the stale RTC domain and
     * discards the write.  Use millis() instead. */
    RTC_REGS->MODE2.RTC_CTRLA =
        RTC_MODE2_CTRLA_MODE_CLOCK        |
        RTC_MODE2_CTRLA_PRESCALER_DIV1024 |
        RTC_MODE2_CTRLA_CLOCKSYNC_Msk;

    {
        uint32_t deadline = millis() + 10u;
        while (!time_reached(deadline)) {}
    }

    /* Step 2: assert ENABLE using RTC_CTRLA_RUNNING (same constant reused
     * in warm-boot restore to keep both writes in sync). */
    RTC_REGS->MODE2.RTC_CTRLA = RTC_CTRLA_RUNNING;

    /* Wait for ENABLE to propagate to the RTC clock domain.  The clock
     * synchroniser is driven by the RTC domain — CLOCK writes are
     * silently dropped until ENABLE has crossed the boundary. */
    {
        uint32_t deadline = millis() + 10u;
        while (!time_reached(deadline)) {}
    }

    {
        rtc_time_t start_time = {
            .second = RTC_MAC_TIME_SECOND,
            .minute = RTC_MAC_TIME_MINUTE,
            .hour   = RTC_MAC_TIME_HOUR,
            .day    = RTC_MAC_TIME_DAY,
            .month  = RTC_MAC_TIME_MONTH,
            .year   = RTC_MAC_TIME_YEAR
        };
        /* CTRLA has propagated; SYNCBUSY reads are safe from this point. */
        rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCK_Msk);
        RTC_REGS->MODE2.RTC_CLOCK = rtc_pack_time(&start_time);
        rtc_wait_sync(RTC_MODE2_SYNCBUSY_CLOCK_Msk);
    }

    /* Mark the backup domain as initialised.  Written last so a power loss
     * during the sequence above leaves GP[0] = 0 and forces a redo. */
    RTC_REGS->MODE2.RTC_GP[0] = RTC_BACKUP_MAGIC;

    s_boot_info.ctrla       = (uint32_t)RTC_REGS->MODE2.RTC_CTRLA;
    s_boot_info.clock_raw   = RTC_REGS->MODE2.RTC_CLOCK;
    s_boot_info.gp0         = RTC_REGS->MODE2.RTC_GP[0];
    s_boot_info.supc_bbps   = SUPC_REGS->SUPC_BBPS;
    s_boot_info.supc_status = SUPC_REGS->SUPC_STATUS;
}

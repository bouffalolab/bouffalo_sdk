
#include <assert.h>

#if defined(CONFIG_BL_SDK)
#include <compiler/compiler_ld.h>
#else
#include <compiler/common.h>
#endif

#include <lmac154.h>
#include <zb_timer.h>

#include <openthread-core-config.h>
#include <openthread_port.h>
#include <openthread/platform/alarm-milli.h>
#include <openthread/platform/alarm-micro.h>

#define OT_ALARM_MAX_MILLI_SEC          (((uint64_t)1 << 36) / 1000)

static int ot_alarm_timer_milli_sec_cnt = 0;

/* zb_timer_get_current_time() is a 32-bit count of 16 us ticks; OpenThread's clocks must not wrap
 * with it, so the tick is extended to 64 bits. A wrap is seen if the clock is read each half wrap. */
static uint32_t ot_alarm_last_tick = 0;
static uint32_t ot_alarm_tick_hi   = 0;

ATTR_TCM_SECTION
static uint64_t ot_alarm_get_ticks64(void)
{
    uint32_t tag  = otrEnterCrit();
    uint32_t tick = zb_timer_get_current_time();

    if (tick < ot_alarm_last_tick) {
        if ((uint32_t)(ot_alarm_last_tick - tick) > 0x80000000u) {
            ot_alarm_tick_hi++; /* the 32-bit tick wrapped */
        } else {
            /* A small step back (e.g. zb_timer re-seeded after PDS) is not a wrap: hold the clock. */
            tick = ot_alarm_last_tick;
        }
    }
    ot_alarm_last_tick = tick;

    uint64_t ticks = ((uint64_t)ot_alarm_tick_hi << 32) | tick;
    otrExitCrit(tag);
    return ticks;
}

/* A tick from the recent past (a frame's timestamp) on the same 64-bit clock as otPlatRadioGetNow(). */
ATTR_TCM_SECTION
uint64_t ot_alarm_ticks64_of(uint32_t tick)
{
    uint64_t now = ot_alarm_get_ticks64();

    return now - (uint32_t)((uint32_t)now - tick);
}

static inline uint32_t ot_alarm_get_now_ms(void)
{
    return (uint32_t)((ot_alarm_get_ticks64() << ZB_TIMER_BITNUM_PER_TICK) / 1000);
}

void ot_alarmInit(void) {}

ATTR_TCM_SECTION
static void otPlatALarm_msTimerCallback(void) 
{
    ot_alarm_timer_milli_sec_cnt --;

    if (ot_alarm_timer_milli_sec_cnt <= 0) {
        zb_timer_stop(ZB_TIMER_THREAD_MS);
        otrNotifyEvent(OT_SYSTEM_EVENT_ALARM_MS_EXPIRED);
    }
    else {
        zb_timer_start(ZB_TIMER_THREAD_MS, zb_timer_get_current_time(), otPlatALarm_msTimerCallback);
    }
}

void otPlatAlarmMilliStartAt(otInstance *aInstance, uint32_t aT0, uint32_t aDt)
{
    uint32_t tag, current, delay_cnt;
    uint64_t delta;

    zb_timer_stop(ZB_TIMER_THREAD_MS);
    ot_alarm_timer_milli_sec_cnt = 0;

    tag = otrEnterCrit();
    current = ot_alarm_get_now_ms();
    if (current - aT0 < aDt) {
        delta = (uint64_t)(aDt - (current - aT0));
        delay_cnt = ((delta % OT_ALARM_MAX_MILLI_SEC) * 1000) >> ZB_TIMER_BITNUM_PER_TICK;
        zb_timer_start(ZB_TIMER_THREAD_MS, zb_timer_get_current_time() + delay_cnt, otPlatALarm_msTimerCallback);

        ot_alarm_timer_milli_sec_cnt = (delta + OT_ALARM_MAX_MILLI_SEC - 1) / OT_ALARM_MAX_MILLI_SEC;
    }

    current = ot_alarm_get_now_ms();
    if (current - aT0 >= aDt) {
        zb_timer_stop(ZB_TIMER_THREAD_MS);
        ot_alarm_timer_milli_sec_cnt = 0;
        otPlatALarm_msTimerCallback();
    }

    otrExitCrit(tag);
}

void otPlatAlarmMilliStop(otInstance *aInstance) 
{
    zb_timer_stop(ZB_TIMER_THREAD_MS);
}

uint32_t otPlatAlarmMilliGetNow(void) 
{
    return ot_alarm_get_now_ms();
}

uint64_t otPlatTimeGet(void)
{
    return ot_alarm_get_ticks64() << ZB_TIMER_BITNUM_PER_TICK;
}

uint16_t otPlatTimeGetXtalAccuracy(void) { return 0; }

uint64_t otPlatRadioGetNow(otInstance *aInstance)
{
    return ot_alarm_get_ticks64() << ZB_TIMER_BITNUM_PER_TICK;
}

#if OPENTHREAD_CONFIG_PLATFORM_USEC_TIMER_ENABLE
ATTR_TCM_SECTION
static void otPlatALarm_usTimerCallback(void)
{
    zb_timer_stop(ZB_TIMER_THREAD_US);
    otrNotifyEvent(OT_SYSTEM_EVENT_ALARM_US_EXPIRED);
}

void otPlatAlarmMicroStartAt(otInstance *aInstance, uint32_t aT0, uint32_t aDt)
{
    uint32_t tag, current;
    uint64_t delta;

    zb_timer_stop(ZB_TIMER_THREAD_US);

    tag = otrEnterCrit();
    current = zb_timer_get_current_time() << ZB_TIMER_BITNUM_PER_TICK;
    if (current - aT0 < aDt) {
        delta = ((uint64_t)(aDt - (current - aT0)) + (1 << ZB_TIMER_BITNUM_PER_TICK) / 2) >> ZB_TIMER_BITNUM_PER_TICK;
        zb_timer_start(ZB_TIMER_THREAD_US, zb_timer_get_current_time() + delta, otPlatALarm_usTimerCallback);
    }

    current = zb_timer_get_current_time() << ZB_TIMER_BITNUM_PER_TICK;
    if (current - aT0 >= aDt) {
        zb_timer_stop(ZB_TIMER_THREAD_US);
        otPlatALarm_usTimerCallback();
    }
    otrExitCrit(tag);
}

void otPlatAlarmMicroStop(otInstance *aInstance)
{
    zb_timer_stop(ZB_TIMER_THREAD_US);
}

uint32_t otPlatAlarmMicroGetNow(void)
{
    return (uint32_t)((uint64_t)zb_timer_get_current_time() << ZB_TIMER_BITNUM_PER_TICK);
}
#endif

void ot_alarmTask(ot_system_event_t sevent) 
{
    if (!(OT_SYSTEM_EVENT_ALARM_ALL_MASK & sevent)) {
        return;
    }

    if (OT_SYSTEM_EVENT_ALARM_MS_EXPIRED & sevent) 
    {
        otPlatAlarmMilliFired(otrGetInstance());
    }

#if OPENTHREAD_CONFIG_PLATFORM_USEC_TIMER_ENABLE
    if (OT_SYSTEM_EVENT_ALARM_US_EXPIRED & sevent)
    {
        otPlatAlarmMicroFired(otrGetInstance());
    }
#endif
}

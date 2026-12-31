/* OpenThread millisecond alarms using FreeRTOS timers and the 64-bit machine clock. */

#include <assert.h>
#include <stdint.h>

#include <FreeRTOS.h>
#include <task.h>
#include <timers.h>

#include <bflb_mtimer.h>

#include <openthread-core-config.h>
#include <openthread_port.h>
#include <openthread/platform/alarm-milli.h>
#include <openthread/platform/time.h>


#ifndef OPENTHREAD_CONFIG_PLATFORM_XTAL_ACCURACY
#define OPENTHREAD_CONFIG_PLATFORM_XTAL_ACCURACY 0
#endif

/* FreeRTOS requires a timer period below half the tick range. */
#define OT_ALARM_MAX_TICKS ((TickType_t)0x3FFFFFFF)
#define OT_RADIO_SYMBOL_US_SHIFT 4 /* IEEE 802.15.4 symbol duration is 16 us. */

static TimerHandle_t     ot_alarm_timer;
static volatile uint32_t ot_alarm_t0;
static volatile uint32_t ot_alarm_dt;
static volatile bool     ot_alarm_armed;

static inline uint32_t ot_alarm_now_ms(void)
{
    return (uint32_t)(bflb_mtimer_get_time_us() / 1000);
}

/* pdMS_TO_TICKS() overflows 32 bits from 71 minutes on, and OpenThread asks for days. */
static TickType_t ot_alarm_ticks(uint32_t ms)
{
    uint64_t ticks = ((uint64_t)ms * configTICK_RATE_HZ) / 1000 + 1; /* rounds up: never fires early */

    return (ticks > OT_ALARM_MAX_TICKS) ? OT_ALARM_MAX_TICKS : (TickType_t)ticks;
}

static void ot_alarm_arm(TickType_t block_ticks)
{
    uint32_t elapsed = ot_alarm_now_ms() - ot_alarm_t0;

    if (elapsed >= ot_alarm_dt) {
        ot_alarm_armed = false;
        otrNotifyEvent(OT_SYSTEM_EVENT_ALARM_MS_EXPIRED);
    } else if (xTimerChangePeriod(ot_alarm_timer, ot_alarm_ticks(ot_alarm_dt - elapsed), block_ticks) != pdPASS) {
        /* Firing early is harmless: OpenThread re-reads the clock and re-arms. */
        otrNotifyEvent(OT_SYSTEM_EVENT_ALARM_MS_EXPIRED);
    }
}

static void ot_alarm_timer_cb(TimerHandle_t timer)
{
    (void)timer;

    if (ot_alarm_armed) {
        ot_alarm_arm(0); /* a period clamped to OT_ALARM_MAX_TICKS; the timer task must not block */
    }
}

void ot_alarmInit(void)
{
    if (ot_alarm_timer == NULL) {
        ot_alarm_timer = xTimerCreate("otAlarm", 1, pdFALSE, NULL, ot_alarm_timer_cb);
        assert(ot_alarm_timer != NULL);
    }
}

void otPlatAlarmMilliStartAt(otInstance *aInstance, uint32_t aT0, uint32_t aDt)
{
    (void)aInstance;

    ot_alarm_t0    = aT0;
    ot_alarm_dt    = aDt;
    ot_alarm_armed = true;
    ot_alarm_arm(portMAX_DELAY);
}

void otPlatAlarmMilliStop(otInstance *aInstance)
{
    (void)aInstance;

    ot_alarm_armed = false;
    xTimerStop(ot_alarm_timer, portMAX_DELAY);
}

uint32_t otPlatAlarmMilliGetNow(void)
{
    return ot_alarm_now_ms();
}

uint64_t otPlatTimeGet(void)
{
    return bflb_mtimer_get_time_us();
}

__attribute__((weak)) uint64_t otPlatRadioGetNow(otInstance *aInstance)
{
    (void)aInstance;
    return otPlatTimeGet();
}

/* Extend a recent frame's 32-bit symbol timestamp on the machine clock. */
uint64_t ot_alarm_ticks64_of(uint32_t tick)
{
    uint64_t now = otPlatTimeGet() >> OT_RADIO_SYMBOL_US_SHIFT;

    return now - (uint32_t)((uint32_t)now - tick);
}

uint16_t otPlatTimeGetXtalAccuracy(void)
{
    return OPENTHREAD_CONFIG_PLATFORM_XTAL_ACCURACY;
}

void ot_alarmTask(ot_system_event_t sevent)
{
    if (OT_SYSTEM_EVENT_ALARM_MS_EXPIRED & sevent) {
        otPlatAlarmMilliFired(otrGetInstance());
    }
}

#include <FreeRTOS.h>
#include <task.h>

#if defined(BL616)
#include "rfparam_adapter.h"
#include "bl616.h"
#elif defined(BL618DG)
#include "rfparam_adapter.h"
#include "bl618dg_glb.h"
#elif defined(BL702L)
#include "bl702l.h"
#elif defined(BL702)
#include "bl702.h"
#endif

#include <bl_sys.h>
#include <bflb_mtd.h>

#include <lmac154.h>
#if defined (BL616) || defined (BL702L)
#include <lmac154_fpt.h>
#endif
#include <zb_timer.h>

#include OPENTHREAD_PROJECT_CORE_CONFIG_FILE
#include <openthread_port.h>
#include <openthread/ncp.h>
#include <openthread/link_raw.h>
#include <openthread/platform/logging.h>

#include "board.h"

void lmac154_app_init(void)
{
    lmac154_init();
    lmac154_enableCoex();
    lmac154_setStd2015Extra(true);
    lmac154_setTxRetry(0);
    lmac154_fptClear();
    lmac154_setEnhAckWaitTime((LMAC154_AIFS + 10 + (6 + 42) * 2) << LMAC154_US_PER_SYMBOL_BITS);
    lmac154_setRxStateWhenIdle(true);

#if defined(BL702L)
    lmac154_setTxRxTransTime(0xA0);
#endif
#if OPENTHREAD_FTD && (defined (BL616) || defined(BL702L))
    lmac154_setFramePendingMode(LMAC154_FPT_ANY);
#endif

    zb_timer_cfg(bflb_mtimer_get_time_us() >> LMAC154_US_PER_SYMBOL_BITS);

    bflb_irq_attach(M154_INT_IRQn, (irq_callback)lmac154_getInterruptCallback(), NULL);
    bflb_irq_enable(M154_INT_IRQn);
}

#if defined(BL618DG) && defined(CONFIG_OT_RCP)
static void app_raw_receive_done(otInstance *aInstance, otRadioFrame *aFrame, otError aError)
{
    otPlatRadioReceiveDone(aInstance, aFrame, aError);
}
#endif

void otrInitUser(otInstance * instance)
{
    otAppNcpInit((otInstance * )instance);

#if defined(BL618DG) && defined(CONFIG_OT_RCP)
    if (otLinkRawSetReceiveDone(instance, &app_raw_receive_done) == OT_ERROR_NONE)
    {
        volatile uint32_t *rx02 = (volatile uint32_t *)(0x2C0000C8);
        *rx02 |= (1U << 17);
    }
#endif

    otPlatLog(OT_LOG_LEVEL_NOTE, OT_LOG_REGION_PLATFORM,
              "rcp-fw built " __DATE__ " " __TIME__);
}

void vApplicationTickHook( void )
{
#ifdef BL616
    lmac154_monitor(10000);
#endif
}

static void prvInitTask(void *pvParameters)
{
    lmac154_app_init();

    struct bflb_device_s *uart0 = bflb_device_get_by_name("uart0");
    ot_uart_init(uart0);

    otrStart();

    vTaskDelete(NULL);
}

int __wrap_printf(const char *fmt, ...)
{
    va_list  ap;
    char     line[160];
    int      n;

    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);

    if (n > 0) {
        otPlatLog(OT_LOG_LEVEL_NOTE, OT_LOG_REGION_PLATFORM, "%s", line);
    }

    return n;
}

int __wrap_puts(const char *s)
{
    otPlatLog(OT_LOG_LEVEL_NOTE, OT_LOG_REGION_PLATFORM, "%s", s);
    return 0;
}

int main(void)
{
    bl_sys_rstinfo_init();

    configASSERT((configMAX_PRIORITIES > 4));

    xTaskCreate(prvInitTask, "init", 1024, NULL, 15, NULL);
    return 0;
}

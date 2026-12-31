
#include <FreeRTOS.h>
#include <task.h>

#if defined(BL616) && defined (CONFIG_LMAC154)
#include <rfparam_adapter.h>
#endif
#if defined (BL616)
#include "bl616.h"
#elif defined(BL618DG) && defined (CONFIG_LMAC154)
#include <rfparam_adapter.h>
#include "bl618dg_glb.h"
#elif defined (BL702L)
#include "bl702l.h"
#elif defined (BL702)
#include "bl702.h"
#endif

#include <bl_sys.h>
#include <bflb_mtimer.h>

#include <bflb_mtd.h>
#if defined(CONFIG_LMAC154)
#include <lmac154.h>
#endif
#if defined(CONFIG_LMAC154_DBG) && CONFIG_LMAC154_DBG
#include <lmac154_dbg.h>
#include <shell.h>
#endif

#include OPENTHREAD_PROJECT_CORE_CONFIG_FILE
#include <openthread_port.h>
#include <openthread/cli.h>
#if defined(CONFIG_THREAD_TPERF)
#include <ot_tperf.h>
#endif
#include "board.h"

static struct bflb_device_s *uart0;

#ifdef CONFIG_SHELL
extern void shell_init_with_task(struct bflb_device_s *shell);
#endif

static void ot_stateChangedCallback(otChangedFlags aFlags, void *aContext)
{
    char string[OT_IP6_ADDRESS_STRING_SIZE];

    if (OT_CHANGED_THREAD_ROLE & aFlags) {
        otDeviceRole role = otThreadGetDeviceRole(otrGetInstance());
        const otNetifAddress *unicastAddrs = otIp6GetUnicastAddresses(otrGetInstance());

        APP_PRINT ("state_role_changed %llu %s, partition id %d\r\n",
                (unsigned long long)(bflb_mtimer_get_time_us() / 1000ULL),
                otThreadDeviceRoleToString(role), otThreadGetPartitionId(otrGetInstance()));

        for (const otNetifAddress *addr = unicastAddrs; addr; addr = addr->mNext) {
            otIp6AddressToString(&addr->mAddress, string, sizeof(string));
            APP_PRINT ("%s\r\n", string);
        }
    }

    if (OT_CHANGED_IP6_ADDRESS_ADDED & aFlags) {
        otDeviceRole role = otThreadGetDeviceRole(otrGetInstance());
        const otNetifAddress *unicastAddrs = otIp6GetUnicastAddresses(otrGetInstance());

        APP_PRINT ("state_address_changed %llu %s, partition id %d\r\n",
                (unsigned long long)(bflb_mtimer_get_time_us() / 1000ULL),
                otThreadDeviceRoleToString(role), otThreadGetPartitionId(otrGetInstance()));

        for (const otNetifAddress *addr = unicastAddrs; addr; addr = addr->mNext) {
            otIp6AddressToString(&addr->mAddress, string, sizeof(string));
            APP_PRINT ("%s\r\n", string);
        }
    }

    if (OT_CHANGED_THREAD_PARTITION_ID & aFlags) {
        APP_PRINT ("st_part %llu %s, partition id %d\r\n",
                  (unsigned long long)(bflb_mtimer_get_time_us() / 1000ULL),
                  otThreadDeviceRoleToString(otThreadGetDeviceRole(otrGetInstance())),
                  otThreadGetPartitionId(otrGetInstance()));
    }
}

static void prvInitTask(void *pvParameters)
{
#if defined(CONFIG_LMAC154_DBG) && CONFIG_LMAC154_DBG
    lmac154_dbg_trace_init();
#endif

    otrStart();

    vTaskDelete(NULL);
}

void otrInitUser(otInstance * instance)
{
    otAppCliInit(instance);

#if defined(CONFIG_THREAD_TPERF)
    if (tperf_init(instance) == 0) {
        printf("[tperf] Initialized\r\n");
    } else {
        printf("[tperf] WARNING: Initialization failed\r\n");
    }
#endif

    if (otDatasetIsCommissioned(otrGetInstance())) {
        otIp6SetEnabled(otrGetInstance(), true);
        otThreadSetEnabled(otrGetInstance(), true);
    }
    otSetStateChangedCallback(otrGetInstance(), ot_stateChangedCallback, NULL);
}

#if defined(CONFIG_FREERTOS_TICK_HOOK)
void vApplicationTickHook( void )
{
#if defined(BL616) && defined(CONFIG_LMAC154)
    lmac154_monitor(10000);
#endif
#if defined(CONFIG_LMAC154_DBG) && CONFIG_LMAC154_DBG
    lmac154_dbg_output();
#endif
}
#endif

int main(void)
{
#if defined BL616 || defined BL702
    bl_sys_rstinfo_init();
#endif

    uart0 = bflb_device_get_by_name("uart0");
#ifdef CONFIG_SHELL
    shell_init_with_task(uart0);
#else
    ot_uart_init(uart0);
#endif

    configASSERT((configMAX_PRIORITIES > 4));

    xTaskCreate(prvInitTask, "init", 1024, NULL, 15, NULL);
    return 0;
}

#if defined(CONFIG_LMAC154_DBG) && CONFIG_LMAC154_DBG
SHELL_CMD_EXPORT_ALIAS(lmac154_dbg_cli, m154, m154 diagnostic cli.);
#endif


#ifndef __RTOS_DEF_H__
#define __RTOS_DEF_H__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/**
 * Type by which tasks are referenced.
 */
typedef void *        rtos_task_t;



typedef void *        rtos_task_handle;

/// RTOS priority
typedef uint32_t      rtos_prio;

/// RTOS task function
typedef void *        rtos_task_fct;

/// RTOS queue
typedef void *        rtos_queue;

/// RTOS semaphore
typedef void *        rtos_semaphore;

/// RTOS mutex
typedef void *        rtos_mutex;


#define g_tskIDLE_PRIORITY 0
#define RTOS_TASK_PRIORITY(prio)  (g_tskIDLE_PRIORITY + (prio))


/// Definitions of the different FHOST task stack size requirements
#define WPA_SMALL_STACK_SIZE   1408
#define WPA_NORMAL_STACK_SIZE  1584
#define WPA_P2P_STACK_SIZE     2048

#ifdef CONFIG_MACSW_P2P
#define WPA_SUPPLICANT_STACK_SIZE   WPA_P2P_STACK_SIZE
#elif defined(WPA_SUPPLICANT_USE_NORMAL_STACK)
#define WPA_SUPPLICANT_STACK_SIZE   WPA_NORMAL_STACK_SIZE
#else
#define WPA_SUPPLICANT_STACK_SIZE   WPA_SMALL_STACK_SIZE
#endif

enum
{
    /// WiFi task stack size
    FHOST_WIFI_STACK_SIZE = 512,
    /// Control task stack size
    FHOST_CNTRL_STACK_SIZE = 512,
    /// RX task stack size
    FHOST_RX_STACK_SIZE = 768,
    /// TX task stack size
    FHOST_TX_STACK_SIZE = 384,
    /// WPA task stack size
    FHOST_WPA_STACK_SIZE = WPA_SUPPLICANT_STACK_SIZE,
    /// IPC task stack size
    FHOST_IPC_STACK_SIZE = 512,
    /// TG send stack size
    FHOST_TG_SEND_STACK_SIZE = 1024,
    /// Ping send stack size
    FHOST_PING_SEND_STACK_SIZE = 256,
    /// Smartconfig task stack size
    FHOST_SMARTCONF_STACK_SIZE = 512,
    /// IPERF task stack size
    FHOST_IPERF_STACK_SIZE = 1024,
    /// DOORBELL task stack size
    FHOST_DOORBELL_STACK_SIZE = 1024,
};

#define RTOS_portTASK_FUNCTION(vFunction, pvParameters) void vFunction(void* pvParameters)
#define RTOS_TASK_FCT(name)        RTOS_portTASK_FUNCTION(name, env)

#define RTOS_TASK_NULL             NULL

#endif

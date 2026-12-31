#ifndef RTOS_H_
#define RTOS_H_

/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

//#include "FreeRTOS.h"
//#include "semphr.h"
//#include "bflb_mtimer.h"

#define INTE_EN (1UL<<3)
#define GLOBAL_INT_DISABLE_LONG_TIME()                                                 \
    do {                                                                               \
        int irq_rest;                                                                  \
        uint32_t btime, etime;                                                         \
        __asm__ volatile ("csrrci %0, mstatus, %1" : "=r" (irq_rest) : "i" (INTE_EN) : "memory"); \
        btime = 0; /* bflb_mtimer_get_time_ms(); */                                    \
                                                                                       \
        /* Increment the critical section nesting level */                             \
        /* CRITICAL_NESTING_INC(); */

#define GLOBAL_INT_RESTORE_LONG_TIME()                                                \
        /* Decrement the critical section nesting level */                            \
        /* CRITICAL_NESTING_DEC(); */                                                 \
        etime = 0; /*bflb_mtimer_get_time_ms();*/                                     \
        /* Restore mstatus to its previous value */                                   \
        __asm__ volatile ("csrw mstatus, %0" : /* no output */ : "r" (irq_rest) : "memory"); \
        if (etime - btime > 5) {                                                      \
          printf("disable interrupt time %u ms too long. %s:%d\r\n",                   \
                  (unsigned int)(etime - btime), __func__, __LINE__);                                 \
        }                                                                             \
    } while (0);

#ifdef CONFIG_HIGH_ISR_STACK
extern int32_t TrapNetCounter;
#endif

#ifdef MACSW_USE_CLIC_THRESHOLD
extern volatile int GLOBAL_INT_DISABLE_has_lock;
extern volatile uint32_t critical_nesting_level;
//extern volatile void *GLOBAL_INT_task_handle;
#define GLOBAL_INT_DISABLE()                                                        \
    do {                                                                            \
    int irq_rest = 0;                                                               \
    if(!TrapNetCounter) {                                                           \
        /* only debug if(!GLOBAL_INT_task_handle) GLOBAL_INT_task_handle = xTaskGetCurrentTaskHandle(); */ \
        /* only debug if(pxCurrentTCB != GLOBAL_INT_task_handle) while(1); */       \
        irq_rest = *(volatile uint32_t *) 0xe0800008;                               \
        if(irq_rest == 0) {                                                         \
            *(volatile uint32_t *) 0xe0800008 = 0x1f000000;                         \
            asm("nop\n nop\n nop\n fence":::"memory"); /* nop_function(); */        \
            GLOBAL_INT_DISABLE_has_lock = 1;                                        \
        }                                                                           \
        critical_nesting_level++;                                                   \
     }
#else
#define GLOBAL_INT_DISABLE() GLOBAL_INT_DISABLE_LONG_TIME()
#endif

#ifdef MACSW_USE_CLIC_THRESHOLD
#define GLOBAL_INT_RESTORE()                                                        \
        if(!TrapNetCounter) {                                                       \
        critical_nesting_level--;                                                   \
        if (0 == critical_nesting_level) {                                          \
            if (irq_rest == 0) {                                                    \
              GLOBAL_INT_DISABLE_has_lock = 0;                                      \
              *(volatile uint32_t *) 0xe0800008 = irq_rest; }                       \
            }                                                                       \
        }                                                                           \
    } while(0);
#else
#define GLOBAL_INT_RESTORE() GLOBAL_INT_RESTORE_LONG_TIME()
#endif

/* Severity values match the SDK log levels; OFF is a threshold, not a severity. */
enum wifi_diag_level {
    WIFI_DIAG_FATAL = 0,
    WIFI_DIAG_ERROR = 1,
    WIFI_DIAG_WARN = 2,
    WIFI_DIAG_INFO = 3,
    WIFI_DIAG_DEBUG = 4,
    WIFI_DIAG_TRACE = 5,
    WIFI_DIAG_OFF = 6,
};

int wifi_verbosity_set(int level);
int wifi_verbosity_get(void);
bool wifi_verbosity_enabled(uint8_t severity);

/**
 ****************************************************************************************
 * @brief Create the RTOS WiFi task.
 *
 * Create the wifi task that will execute the wifi UMAC and LMAC layer.
 *
 * @return 0 on success and != 0 if error occurred.
 ****************************************************************************************
 */
void wifi_task_create(void) __attribute__((deprecated("handled by SYSINIT; will be removed in Bouffalo SDK v3")));

/**
 ****************************************************************************************
 * @brief Wait indefinitely for a Wi-Fi task notification from @ref wifi_task_resume.
 ****************************************************************************************
 */
void wifi_task_suspend(void);

#define WIFI_TASK_WAIT_FOREVER UINT32_MAX

/** Wait on the same notification as wifi_task_suspend(). Zero polls without blocking;
 *  WIFI_TASK_WAIT_FOREVER waits indefinitely. Positive finite waits use at least one tick. */
void wifi_task_wait_notification(uint32_t timeout_ms);

/**
 ****************************************************************************************
 * @brief Notify the Wi-Fi task, including when it has not yet started waiting.
 *
 * @param[in] isr Indicates if called from ISR
 ****************************************************************************************
 */
void wifi_task_resume(bool isr);

/**
 ****************************************************************************************
 * @brief Get the system running time in milliseconds.
 *
 * @param[in] isr Indicates if called from ISR
 ****************************************************************************************
 */
uint32_t wifi_sys_now_ms(bool isr);

/* Busy-wait independently of the MAC timer, including during timer restore. */
void macsw_platform_delay_us(uint32_t us);

#if defined(MACSW_TWT) && MACSW_TWT && defined(CFG_WIFI_TWT_PDS15_ENABLE)
int macsw_platform_get_time_us(uint64_t *time_us);
#endif


/**
 ****************************************************************************************
 * @brief Formatted output to system log.
 *
 * @param[in] priority Legacy priority: 0=error, 1=warning, 2=info, 3=debug,
 *                     4=raw (optional D_ module/severity prefixes).
 * @param[in] fmt Format string
 ****************************************************************************************
 */
/* Deprecated alias: now clips all automatic syslog output, not just FW prints.
 * Explicit console queries are independent of this automatic-log control. */
#if defined(CONFIG_NO_FW_BL_LOG_PRINT) && !defined(CONFIG_MACSW_LOG_NO_PRINT)
#define CONFIG_MACSW_LOG_NO_PRINT 1
#endif

#if defined(CONFIG_MACSW_LOG_NO_PRINT) || defined(CONFIG_LOG_DISABLE)
    #pragma GCC diagnostic ignored "-Wunused-but-set-variable"
    #define wifi_syslog(...) ((void)0)
#else
    void __attribute__((used)) __attribute__((__format__(__printf__, 2, 3)))
    wifi_syslog(int priority, const char *fmt, ...);
#endif

#endif // RTOS_H_

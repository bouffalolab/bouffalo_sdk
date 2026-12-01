/*
 * FreeRTOS Kernel V10.2.1
 * Copyright (C) 2019 Amazon.com, Inc. or its affiliates.  All Rights Reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * http://www.FreeRTOS.org
 * http://aws.amazon.com/freertos
 *
 * 1 tab == 4 spaces!
 */
/* CMake supplies the application header path only when CONFIG_COMPAT_V2 is enabled. */
#ifdef SDK_FREERTOS_APP_CONFIG
#include SDK_FREERTOS_APP_CONFIG
#else

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* SDK builds force-include the generated Kconfig header. Keep defaults for
 * standalone consumers that do not run the SDK configuration step. */
#define configCPU_CLOCK_HZ                       ((uint32_t)1000000)
#ifdef CONFIG_FREERTOS
#define configTICK_RATE_HZ                       ((TickType_t)CONFIG_FREERTOS_TICK_RATE_HZ)
#define configMAX_PRIORITIES                     CONFIG_FREERTOS_MAX_PRIORITIES
#define configMINIMAL_STACK_SIZE                 CONFIG_FREERTOS_MINIMAL_STACK_SIZE
#define configTOTAL_HEAP_SIZE                    ((size_t)CONFIG_FREERTOS_TOTAL_HEAP_KB * 1024)
#define configMAX_TASK_NAME_LEN                  CONFIG_FREERTOS_MAX_TASK_NAME_LEN
#define configQUEUE_REGISTRY_SIZE                CONFIG_FREERTOS_QUEUE_REGISTRY_SIZE
#define configCHECK_FOR_STACK_OVERFLOW           CONFIG_FREERTOS_CHECK_FOR_STACK_OVERFLOW
#define configTIMER_QUEUE_LENGTH                 CONFIG_FREERTOS_TIMER_QUEUE_LENGTH
#define configTIMER_TASK_STACK_DEPTH             CONFIG_FREERTOS_TIMER_TASK_STACK_DEPTH
#define configTASK_NOTIFICATION_ARRAY_ENTRIES    CONFIG_FREERTOS_TASK_NOTIFICATION_ENTRIES
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS  CONFIG_FREERTOS_TLS_POINTERS
#else
#define configTICK_RATE_HZ                       ((TickType_t)1000)
#define configMAX_PRIORITIES                     32
#define configMINIMAL_STACK_SIZE                 128
#define configTOTAL_HEAP_SIZE                    ((size_t)24 * 1024)
#define configMAX_TASK_NAME_LEN                  16
#define configQUEUE_REGISTRY_SIZE                8
#define configCHECK_FOR_STACK_OVERFLOW           2
#define configTIMER_QUEUE_LENGTH                 4
#define configTIMER_TASK_STACK_DEPTH             configMINIMAL_STACK_SIZE
#define configTASK_NOTIFICATION_ARRAY_ENTRIES    1
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS  0
#endif

#ifdef CONFIG_FREERTOS_IDLE_HOOK
#define configUSE_IDLE_HOOK                      1
#else
#define configUSE_IDLE_HOOK                      0
#endif
#ifdef CONFIG_FREERTOS_TICK_HOOK
#define configUSE_TICK_HOOK                      1
#else
#define configUSE_TICK_HOOK                      0
#endif
#if defined(CONFIG_FREERTOS_MALLOC_FAILED_HOOK) || !defined(CONFIG_FREERTOS)
#define configUSE_MALLOC_FAILED_HOOK             1
#else
#define configUSE_MALLOC_FAILED_HOOK             0
#endif
#if defined(CONFIG_FREERTOS_APPLICATION_TASK_TAG) || !defined(CONFIG_FREERTOS)
#define configUSE_APPLICATION_TASK_TAG          1
#else
#define configUSE_APPLICATION_TASK_TAG          0
#endif
#ifdef CONFIG_FREERTOS_TLS_DELETE_CALLBACKS
#define configTHREAD_LOCAL_STORAGE_DELETE_CALLBACKS 1
#endif
#ifdef CONFIG_FREERTOS_STACK_HIGH_WATER_MARK
#define INCLUDE_uxTaskGetStackHighWaterMark      1
#endif
#ifdef CONFIG_FREERTOS_GET_IDLE_TASK_HANDLE
#define INCLUDE_xTaskGetIdleTaskHandle           1
#endif
#ifdef CONFIG_FREERTOS_RECORD_STACK_HIGH_ADDRESS
#define configRECORD_STACK_HIGH_ADDRESS          1
#endif
#ifdef CONFIG_FREERTOS_STACK_FROM_OCRAM
#define configSTACK_ALLOCATION_FROM_SEPARATE_HEAP 1
#endif

#define configSUPPORT_STATIC_ALLOCATION          1
#define configUSE_PREEMPTION                     1
#if defined(CONFIG_FREERTOS) && !defined(CONFIG_FREERTOS_TIME_SLICING)
#define configUSE_TIME_SLICING                   0
#endif
#define configUSE_TRACE_FACILITY                 1
#define configUSE_STATS_FORMATTING_FUNCTIONS     1
#define configUSE_16_BIT_TICKS                   0
#define configIDLE_SHOULD_YIELD                  0
#define configUSE_MUTEXES                        1
#define configUSE_RECURSIVE_MUTEXES              1
#define configUSE_COUNTING_SEMAPHORES            1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  1
#if defined(CONFIG_FREERTOS_POSIX_ERRNO) || !defined(CONFIG_FREERTOS)
#define configUSE_POSIX_ERRNO                    1
#endif
#define configUSE_CO_ROUTINES                   0
#define configMAX_CO_ROUTINE_PRIORITIES          2
#define configUSE_TIMERS                         1
#define configTIMER_TASK_PRIORITY                (configMAX_PRIORITIES - 1)

#ifndef uartPRIMARY_PRIORITY
#define uartPRIMARY_PRIORITY                     (configMAX_PRIORITIES - 3)
#endif

#define INCLUDE_vTaskPrioritySet                 1
#define INCLUDE_uxTaskPriorityGet                1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskCleanUpResources            1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_eTaskGetState                    1
#define INCLUDE_xTimerPendFunctionCall           1
#define INCLUDE_xTaskAbortDelay                  1
#define INCLUDE_xTaskGetHandle                   1
#define INCLUDE_xSemaphoreGetMutexHolder        1

#include <stdint.h>
#include <stdio.h>

void vApplicationMallocFailedHook(void);
void vAssertCalled(void);

#define configASSERT(x)                       \
    do {                                      \
        if (!(x)) {                           \
            printf("file [%s]\r\n", __FILE__); \
            printf("func [%s]\r\n", __func__); \
            printf("line [%d]\r\n", __LINE__); \
            printf("%s\r\n", #x);              \
            vAssertCalled();                  \
        }                                     \
    } while (0)

#ifdef CONFIG_FREERTOS_TICKLESS_IDLE
#define configUSE_TICKLESS_IDLE                  1
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP    CONFIG_FREERTOS_EXPECTED_IDLE_TICKS
void vApplicationSleep(uint32_t expected_idle_ticks);
#define portSUPPRESS_TICKS_AND_SLEEP(ticks)      vApplicationSleep(ticks)
#if defined(CONFIG_TICKLESS_ACCURATE)
#define config_CUSTOM_TICKLESS                   2
#elif defined(CONFIG_TICKLESS_EXT)
#define config_CUSTOM_TICKLESS                   1
#endif
#else
#define configUSE_TICKLESS_IDLE                  0
#endif

#ifdef CONFIG_FREERTOS_RUN_TIME_STATS
#define configGENERATE_RUN_TIME_STATS            1
#ifdef CONFIG_FREERTOS_RUN_TIME_STATS_64BIT
#define configRUN_TIME_COUNTER_TYPE              uint64_t
#endif
#ifdef CONFIG_FREERTOS_RUN_TIME_STATS_CYCLE
uint64_t freertos_run_time_cycle_count(void);
void freertos_reset_run_time_cycle_count(void);
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() freertos_reset_run_time_cycle_count()
#define portGET_RUN_TIME_COUNTER_VALUE()         freertos_run_time_cycle_count()
#else
uint64_t bflb_mtimer_get_time_us(void);
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() ((void)0)
#define portGET_RUN_TIME_COUNTER_VALUE()         bflb_mtimer_get_time_us()
#endif
#else
#define configGENERATE_RUN_TIME_STATS            0
#endif

#ifdef CONFIG_FREERTOS_CPU_CORE_CLOCK_HZ
#define configCPU_CORE_CLOCK_HZ                  CONFIG_FREERTOS_CPU_CORE_CLOCK_HZ
#endif

#endif /* FREERTOS_CONFIG_H */

#endif /* SDK v2 application configuration */

#if defined(CONFIG_TICKLESS_EXT) && defined(TICKLESS_DEBUG) && !defined(configPRE_SUPPRESS_TICKS_AND_SLEEP_PROCESSING)
struct xLIST;
void tickless_debug_record_next_wake(const struct xLIST *delayed_tasks);
/* The idle task calls this hook with the scheduler suspended. */
#define configPRE_SUPPRESS_TICKS_AND_SLEEP_PROCESSING(ticks) tickless_debug_record_next_wake(pxDelayedTaskList)
#endif

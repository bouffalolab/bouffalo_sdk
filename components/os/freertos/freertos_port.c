#include <stdio.h>
#include <stdlib.h>

#if defined(BFLB_USE_PICOLIBC)
#include <errno.h>
#undef errno
extern __thread int errno;
#endif

#include <FreeRTOS.h>
#include "semphr.h"
#if defined(CONFIG_BACKTRACE)
#include "backtrace.h"
#endif

#if defined(CONFIG_FREERTOS_RUN_TIME_STATS_CYCLE)
uint64_t freertos_run_time_cycle_count(void)
{
#if __riscv_xlen == 32
    uint32_t high, low, high_after;

    do {
        __asm__ volatile("rdcycleh %0" : "=r"(high));
        __asm__ volatile("rdcycle %0" : "=r"(low));
        __asm__ volatile("rdcycleh %0" : "=r"(high_after));
    } while (high != high_after);

    return ((uint64_t)high << 32) | low;
#else
    uint64_t cycles;
    __asm__ volatile("rdcycle %0" : "=r"(cycles));
    return cycles;
#endif
}

void freertos_reset_run_time_cycle_count(void)
{
    __asm__ volatile("csrw mcycle, zero");
}
#endif

__attribute__((weak)) void vAssertCalled(void)
{
#if defined(CONFIG_BACKTRACE)
    backtrace_now();
#endif
    printf("vAssertCalled\r\n");
    abort();
}

__attribute__((weak)) void vApplicationTickHook(void)
{
    //printf("vApplicationTickHook\r\n");
}

__attribute__((weak)) void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    printf("vApplicationStackOverflowHook %s\r\n", pcTaskName);
    abort();
}

__attribute__((weak)) void vApplicationMallocFailedHook(void)
{
    printf("vApplicationMallocFailedHook\r\n");

    abort();
}

__attribute__((weak)) void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize)
{
    /* If the buffers to be provided to the Idle task are declared inside this
    function then they must be declared static - otherwise they will be allocated on
    the stack and so not exists after this function exits. */
    static StaticTask_t xIdleTaskTCB;
    static StackType_t uxIdleTaskStack[configMINIMAL_STACK_SIZE];

    /* Pass out a pointer to the StaticTask_t structure in which the Idle task's
    state will be stored. */
    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;

    /* Pass out the array that will be used as the Idle task's stack. */
    *ppxIdleTaskStackBuffer = uxIdleTaskStack;

    /* Pass out the size of the array pointed to by *ppxIdleTaskStackBuffer.
    Note that, as the array is necessarily of type StackType_t,
    configMINIMAL_STACK_SIZE is specified in words, not bytes. */
    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

/* configSUPPORT_STATIC_ALLOCATION and configUSE_TIMERS are both set to 1, so the
application must provide an implementation of vApplicationGetTimerTaskMemory()
to provide the memory that is used by the Timer service task. */
__attribute__((weak)) void vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize)
{
    /* If the buffers to be provided to the Timer task are declared inside this
    function then they must be declared static - otherwise they will be allocated on
    the stack and so not exists after this function exits. */
    static StaticTask_t xTimerTaskTCB;
    static StackType_t uxTimerTaskStack[configTIMER_TASK_STACK_DEPTH];

    /* Pass out a pointer to the StaticTask_t structure in which the Timer
    task's state will be stored. */
    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;

    /* Pass out the array that will be used as the Timer task's stack. */
    *ppxTimerTaskStackBuffer = uxTimerTaskStack;

    /* Pass out the size of the array pointed to by *ppxTimerTaskStackBuffer.
    Note that, as the array is necessarily of type StackType_t,
    configTIMER_TASK_STACK_DEPTH is specified in words, not bytes. */
    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}

int *__errno(void)
{
#if defined(BFLB_USE_PICOLIBC)
    return &errno;
#elif ( configUSE_POSIX_ERRNO == 1 )
    extern int FreeRTOS_errno;
    return &FreeRTOS_errno;
#else
    static int errno_value = 0;
    return &errno_value;
#endif
}

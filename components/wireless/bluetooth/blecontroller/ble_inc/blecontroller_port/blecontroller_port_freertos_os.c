#ifdef BLECONTROLLER_USE_OS_PORT

#include "blecontroller_port_os.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

void blecontroller_task_new(blecontroller_task_fn_t entry, const char *name,
                           uint32_t stack_bytes, uint8_t priority, uint32_t *handle)
{
    xTaskCreate(entry, name, stack_bytes / sizeof(StackType_t), NULL, priority,
                (TaskHandle_t *)handle);
}

void blecontroller_task_delete(uint32_t handle)
{
    vTaskDelete((TaskHandle_t)(uintptr_t)handle);
}

uint8_t blecontroller_task_get_priority(uint32_t handle)
{
    return uxTaskPriorityGet((TaskHandle_t)(uintptr_t)handle);
}

void blecontroller_task_delay(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

bool blecontroller_is_in_isr(void)
{
    return xPortIsInsideInterrupt() != 0;
}

blecontroller_queue_t blecontroller_queue_new(uint32_t length, uint32_t item_size)
{
    return xQueueCreate(length, item_size);
}

void blecontroller_queue_free(blecontroller_queue_t queue)
{
    vQueueDelete(queue);
}

bool blecontroller_queue_send(blecontroller_queue_t queue, const void *msg, uint32_t timeout_ticks)
{
    return xQueueSend(queue, msg, (TickType_t)timeout_ticks) == pdTRUE;
}

bool blecontroller_queue_recv(blecontroller_queue_t queue, void *msg, uint32_t timeout_ticks)
{
    return xQueueReceive(queue, msg, (TickType_t)timeout_ticks) == pdTRUE;
}

void blecontroller_queue_send_from_isr(blecontroller_queue_t queue, const void *msg)
{
    BaseType_t higher_priority_task_woken = pdFALSE;

    xQueueSendFromISR(queue, msg, &higher_priority_task_woken);
    if (higher_priority_task_woken == pdTRUE) {
        portYIELD_FROM_ISR(higher_priority_task_woken);
    }
}

void blecontroller_free(void *ptr)
{
    vPortFree(ptr);
}

#endif

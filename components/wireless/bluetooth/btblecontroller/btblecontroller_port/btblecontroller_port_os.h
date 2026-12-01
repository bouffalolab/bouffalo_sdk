#ifndef BTBLECONTROLLER_PORT_OS_API_H_
#define BTBLECONTROLLER_PORT_OS_API_H_

#include <stddef.h>
#include <stdint.h>

#if defined(CONFIG_FREERTOS)
typedef void *btblecontroller_QueueHandle_t;
#if defined(CONFIG_BLE_BEACON_ONLY)
extern const int btblecontroller_task_tcb_size;
extern uint32_t *g_bl_ctrl_task_stack;
extern void *g_bl_ctrl_task_tcb;
#endif
#elif defined(CONFIG_OPENHARMONY)
typedef rtos_queue btblecontroller_QueueHandle_t;
#elif defined(CONFIG_AOS)
typedef aos_queue_t btblecontroller_QueueHandle_t;
#elif defined(CONFIG_ZEPHYR)
typedef struct k_msgq* btblecontroller_QueueHandle_t;
#endif

typedef void (*btblecontroller_TaskFunction_t)(void *);

int btblecontroller_task_new(btblecontroller_TaskFunction_t taskFunction,const char *name, int stack_size, void *arg, int prio,void *taskHandler);
void btblecontroller_task_delete(uint32_t taskHandler);
int btblecontroller_queue_new(uint32_t size, uint32_t max_msg,btblecontroller_QueueHandle_t *queue);
void btblecontroller_queue_free(btblecontroller_QueueHandle_t q);
int btblecontroller_queue_send(btblecontroller_QueueHandle_t q, void *msg, uint32_t size, uint32_t timeout);
int btblecontroller_queue_recv(btblecontroller_QueueHandle_t q, void *msg, uint32_t timeout);
int btblecontroller_queue_send_from_isr(btblecontroller_QueueHandle_t q, void *msg, uint32_t size);
int btblecontroller_xport_is_inside_interrupt(void);
void btblecontroller_task_delay(uint32_t ms);
void *btblecontroller_task_get_current_task_handle(void);
void *btblecontroller_malloc(size_t xWantedSize);
void btblecontroller_free(void *buf);
#endif

#ifndef BLECONTROLLER_PORT_OS_H
#define BLECONTROLLER_PORT_OS_H

#include <stdbool.h>
#include <stdint.h>

typedef void (*blecontroller_task_fn_t)(void *);
typedef void *blecontroller_queue_t;

void blecontroller_task_new(blecontroller_task_fn_t entry, const char *name,
                           uint32_t stack_bytes, uint8_t priority, uint32_t *handle);
void blecontroller_task_delete(uint32_t handle);
uint8_t blecontroller_task_get_priority(uint32_t handle);
void blecontroller_task_delay(uint32_t ms);
bool blecontroller_is_in_isr(void);

blecontroller_queue_t blecontroller_queue_new(uint32_t length, uint32_t item_size);
void blecontroller_queue_free(blecontroller_queue_t queue);
bool blecontroller_queue_send(blecontroller_queue_t queue, const void *msg, uint32_t timeout_ticks);
bool blecontroller_queue_recv(blecontroller_queue_t queue, void *msg, uint32_t timeout_ticks);
void blecontroller_queue_send_from_isr(blecontroller_queue_t queue, const void *msg);

void blecontroller_free(void *ptr);

#endif

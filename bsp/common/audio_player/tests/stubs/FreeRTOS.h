#ifndef TEST_FREERTOS_H
#define TEST_FREERTOS_H
#include <stdint.h>
#include <stddef.h>
typedef uint32_t StackType_t;
typedef uint32_t TickType_t;
typedef struct { int unused; } StaticTask_t;
typedef void *TaskHandle_t;
typedef void *QueueHandle_t;
#define pdTRUE 1
#define configTICK_RATE_HZ 1000U
#define portMAX_DELAY      UINT32_MAX
#define pdMS_TO_TICKS(x) (x)
#endif

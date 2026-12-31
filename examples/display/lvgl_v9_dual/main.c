/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "bflb_mtimer.h"
#include "demos/benchmark/lv_demo_benchmark.h"
#include "port/dual_display.h"
#include "port/dual_lvgl.h"

#define DISPLAY_START_DELAY_MS 3000u

static lv_demo_benchmark_t benchmarks[DUAL_DISPLAY_COUNT];
static unsigned summary_display;

static uint32_t tick_ms(void)
{
    return (uint32_t)bflb_mtimer_get_time_ms();
}

static void lvgl_log(lv_log_level_t level, const char *message)
{
    (void)level;
    if (summary_display) {
        printf("[display %u]", summary_display);
    }
    printf("[LVGL] %s", message);
}

static void finish_benchmark(lv_demo_benchmark_t *benchmark, const lv_demo_benchmark_summary_t *summary)
{
    unsigned index = (unsigned)(benchmark - benchmarks);
    dual_lvgl_finish(index);
    summary_display = index + 1;
    lv_demo_benchmark_summary_display(benchmark, summary);
    summary_display = 0;
}

static void benchmark_task(void *arg)
{
    (void)arg;
    int ret = dual_display_init();
    if (ret) {
        printf("[dual] initialization failed: %d\r\n", ret);
        vTaskDelete(NULL);
        return;
    }

    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_log_register_print_cb(lvgl_log);

    unsigned opened = 0;
    for (; opened < DUAL_DISPLAY_COUNT; opened++) {
        ret = dual_lvgl_open(opened, dual_display_get(opened));
        if (ret) {
            printf("[display %u] LVGL initialization failed: %d\r\n", opened + 1, ret);
            goto close_lvgl;
        }
        lv_demo_benchmark_start(&benchmarks[opened], dual_lvgl_get(opened), finish_benchmark);

        if (opened + 1 < DUAL_DISPLAY_COUNT) {
            uint32_t start = lv_tick_get();
            while (lv_tick_elaps(start) < DISPLAY_START_DELAY_MS) {
                lv_timer_handler();
                vTaskDelay(1);
            }
        }
    }

    for (;;) {
        lv_timer_handler();
        vTaskDelay(1);
    }

close_lvgl:
    while (opened) {
        dual_lvgl_close(--opened);
    }
    lv_deinit();
    ret = dual_display_deinit();
    if (ret) {
        printf("[dual] deinit failed: %d\r\n", ret);
    }
    vTaskDelete(NULL);
}

int main(void)
{
    if (xTaskCreate(benchmark_task, "lvgl_dual", 4096, NULL, configMAX_PRIORITIES - 2, NULL) != pdPASS) {
        printf("[dual] failed to create LVGL task\r\n");
        return -1;
    }
    return 0;
}

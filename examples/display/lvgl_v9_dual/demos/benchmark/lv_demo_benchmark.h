/**
 * @file lv_demo_benchmark.h
 *
 */

#ifndef LV_DEMO_BENCHMARK_H
#define LV_DEMO_BENCHMARK_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "lvgl.h"

#if LV_USE_DEMO_BENCHMARK

/*********************
 *      DEFINES
 *********************/
#if LV_DEMO_BENCHMARK_ALIGNED_FONTS

LV_FONT_DECLARE(lv_font_benchmark_montserrat_12_aligned)
LV_FONT_DECLARE(lv_font_benchmark_montserrat_14_aligned)
LV_FONT_DECLARE(lv_font_benchmark_montserrat_16_aligned)
LV_FONT_DECLARE(lv_font_benchmark_montserrat_18_aligned)
LV_FONT_DECLARE(lv_font_benchmark_montserrat_20_aligned)
LV_FONT_DECLARE(lv_font_benchmark_montserrat_24_aligned)
LV_FONT_DECLARE(lv_font_benchmark_montserrat_26_aligned)

#else

/** Make sure that the aligned fonts are not built when not used */
#define LV_FONT_BENCHMARK_MONTSERRAT_12_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_14_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_16_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_18_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_20_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_22_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_24_ALIGNED 0
#define LV_FONT_BENCHMARK_MONTSERRAT_26_ALIGNED 0

#endif /*LV_DEMO_BENCHMARK_ALIGNED_FONTS*/

/**********************
 *      TYPEDEFS
 **********************/

#define LV_DEMO_BENCHMARK_SCENE_COUNT 16

typedef struct {
    uint32_t cpu_sum;
    uint32_t fps_sum;
    uint32_t render_sum;
    uint32_t flush_sum;
    uint32_t sample_count;
} lv_demo_benchmark_samples_t;

typedef struct {
    uint32_t total_avg_fps;
    uint32_t total_avg_cpu;
    uint32_t total_avg_render_time;
    uint32_t total_avg_flush_time;
    uint32_t valid_scene_cnt;
} lv_demo_benchmark_summary_t;

typedef struct lv_demo_benchmark lv_demo_benchmark_t;
typedef void (*lv_demo_benchmark_on_end_cb_t)(lv_demo_benchmark_t * bench, const lv_demo_benchmark_summary_t * summary);

struct lv_demo_benchmark {
    lv_display_t * display;
    lv_obj_t * screen;
    lv_obj_t * title;
    lv_demo_benchmark_on_end_cb_t done;
    uint32_t scene_index;
    uint32_t random_index;
    bool skip_sample;
    lv_demo_benchmark_samples_t samples[LV_DEMO_BENCHMARK_SCENE_COUNT];
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Run all benchmark scenes.
 *
 * On the summary end screen the values shall be interpreted according to the following:
 * - CPU usage:
 *    - If `LV_SYSMON_GET_IDLE` is not modified it's measured based on the time spent in
 *      `lv_timer_handler`.
 *    - If an (RT)OS is used `LV_SYSMON_GET_IDLE` can be changed to a custom function
 *      which returns the idle percentage of idle task.
 *
 * - FPS: successful refreshes delivered to this panel per second.
 *
 * - Render time: LVGL spent this much time with rendering only. It's not aware of task yielding,
 *   but simply the time difference between the start and end of the rendering is measured
 *
 * - Flush time: It's the sum of
 *     - the time spent in the `flush_cb` and
 *     - the time spent with waiting for flush ready.
 */
void lv_demo_benchmark_start(lv_demo_benchmark_t * bench, lv_display_t * display, lv_demo_benchmark_on_end_cb_t done);

/** Display the scene results for this instance and log its summary. */
void lv_demo_benchmark_summary_display(lv_demo_benchmark_t * bench, const lv_demo_benchmark_summary_t * summary);

/**********************
 *      MACROS
 **********************/

#endif /*LV_USE_DEMO_BENCHMARK*/

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /*LV_DEMO_BENCHMARK_H*/

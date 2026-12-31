/* SPDX-License-Identifier: Apache-2.0 */
#include "dual_display.h"
#include "display_os.h"
#include "dual_lvgl.h"
#include "lvgl_private.h"
#include "mm.h"

#define BUFFER_ALIGN 64u

typedef struct {
    display_t *panel;
    lv_display_t *display;
    display_info_t info;
    void *buffers[2];
    size_t pixel_bytes;
    display_os_sem_t draw_done;
    int draw_result;
    bool draw_pending;
    uint32_t frames;
    uint32_t sampled_frames;
    uint32_t errors;
    bool refresh_failed;
    bool backlight_set;
    bool benchmark_done;
} dual_port_t;

static dual_port_t ports[DUAL_DISPLAY_COUNT];

static lv_color_format_t lvgl_color_format(display_format_t format)
{
    switch (format) {
        case DISPLAY_FMT_RGB565:
            return LV_COLOR_FORMAT_RGB565;
        case DISPLAY_FMT_RGB888:
            return LV_COLOR_FORMAT_RGB888;
        case DISPLAY_FMT_XRGB8888:
            return LV_COLOR_FORMAT_XRGB8888;
        default:
            return LV_COLOR_FORMAT_UNKNOWN;
    }
}

static void round_draw_area(lv_event_t *event)
{
    dual_port_t *port = lv_event_get_user_data(event);
    lv_area_t *area = lv_event_get_param(event);
    int32_t x_align = port->info.x_align;
    int32_t y_align = port->info.y_align;

    area->x1 = area->x1 / x_align * x_align;
    area->x2 = (area->x2 + x_align) / x_align * x_align - 1;
    area->y1 = area->y1 / y_align * y_align;
    area->y2 = (area->y2 + y_align) / y_align * y_align - 1;
}

static void draw_done(display_t *panel, const display_event_t *event, void *ctx)
{
    dual_port_t *port = ctx;

    (void)panel;
    if (event->type == DISPLAY_EVT_DRAW_DONE) {
        port->draw_result = event->result;
        display_os_sem_give(&port->draw_done);
    }
}

static void finish_flush(dual_port_t *port, int ret)
{
    if (ret) {
        if (!port->errors++) {
            LV_LOG_ERROR("Display %u flush failed (%d)", (unsigned)(port - ports) + 1, ret);
        }
        port->refresh_failed = true;
    }
    if (lv_display_flush_is_last(port->display)) {
        if (!port->refresh_failed) {
            port->frames++;
            if (!port->backlight_set) {
                LV_LOG("[display %u] first frame %ux%u at %lu ms\r\n", (unsigned)(port - ports) + 1, (unsigned)port->info.width, (unsigned)port->info.height, (unsigned long)lv_tick_get());
                ret = display_set_backlight(port->panel, DISPLAY_BACKLIGHT_MAX);
                if (ret && ret != -ENOTSUP) {
                    LV_LOG_WARN("Display %u backlight failed (%d)", (unsigned)(port - ports) + 1, ret);
                }
                port->backlight_set = true;
            }
        }
        port->refresh_failed = false;
    }
    lv_display_flush_ready(port->display);
}

static void collect_draw(dual_port_t *port, uint32_t timeout_ms)
{
    if (port->draw_pending && !display_os_sem_take(&port->draw_done, timeout_ms)) {
        port->draw_pending = false;
        finish_flush(port, port->draw_result);
    }
}

static void flush_wait(lv_display_t *display)
{
    collect_draw(lv_display_get_user_data(display), DISPLAY_OS_WAIT_FOREVER);
}

static void sample_performance(lv_timer_t *timer)
{
    lv_display_t *display = lv_timer_get_user_data(timer);
    dual_port_t *port = lv_display_get_user_data(display);

    /* Include a completed last block even if LVGL has not requested another flush. */
    collect_draw(port, 0);
    /* Keep LVGL's native refresh count on the summary page. */
    if (!port->benchmark_done) {
        display->perf_sysmon_info.measured.refr_cnt = port->frames - port->sampled_frames;
        port->sampled_frames = port->frames;
    }
    lv_sysmon_performance_dump(display);
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    dual_port_t *port = lv_display_get_user_data(display);
    display_draw_area_t rect = {
        .x = (uint16_t)area->x1,
        .y = (uint16_t)area->y1,
        .w = (uint16_t)lv_area_get_width(area),
        .h = (uint16_t)lv_area_get_height(area),
    };
    size_t bytes = (size_t)rect.w * rect.h * port->pixel_bytes;
    int ret = display_draw_async(port->panel, &rect, pixels, bytes);

    if (ret) {
        finish_flush(port, ret);
        return;
    }
    port->draw_pending = true;
    if (!port->backlight_set && lv_display_flush_is_last(display)) {
        flush_wait(display);
    }
}

static void *allocate_buffer(size_t bytes)
{
    const uint32_t flags[] = {
#ifdef CONFIG_PSRAM
        MM_FLAG_HEAP_PSRAM_0 | MM_FLAG_ALIGN_64BYTE,
#endif
        MM_FLAG_HEAP_DEFAULT | MM_FLAG_ALIGN_64BYTE,
    };

    return kmalloc_prefer(bytes, flags, sizeof(flags) / sizeof(flags[0]));
}

static int configure_buffers(dual_port_t *port, lv_color_format_t format)
{
    const display_info_t *info = &port->info;
    uint32_t line = (uint32_t)info->width * port->pixel_bytes;
    uint32_t rows = (info->height + 9u) / 10u;

    if (!line || lv_draw_buf_width_to_stride(info->width, format) != line || info->buf_align > BUFFER_ALIGN) {
        return -ENOTSUP;
    }
    if (info->width % info->x_align || info->height % info->y_align) {
        return -ENOTSUP;
    }

    /* Fit a tenth of the screen within the bus transfer limit. */
    rows = (rows + info->y_align - 1) / info->y_align * info->y_align;
    uint32_t max_rows = info->max_draw_bytes / line;
    if (rows > max_rows) {
        rows = max_rows / info->y_align * info->y_align;
    }
    if (!rows) {
        return -ENOTSUP;
    }

    uint32_t bytes = line * rows;
    for (unsigned i = 0; i < 2; ++i) {
        port->buffers[i] = allocate_buffer(bytes);
        if (!port->buffers[i]) {
            return -ENOMEM;
        }
    }
    lv_display_set_buffers(port->display, port->buffers[0], port->buffers[1], bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    return 0;
}

int dual_lvgl_open(unsigned index, display_t *panel)
{
    dual_port_t *port = &ports[index];
    lv_color_format_t format;
    int ret;

    ret = display_get_info(panel, &port->info);
    if (ret) {
        return ret;
    }
    format = lvgl_color_format(port->info.format);
    if (format == LV_COLOR_FORMAT_UNKNOWN) {
        return -ENOTSUP;
    }
    ret = display_os_sem_init(&port->draw_done);
    if (ret) {
        return ret;
    }
    display_os_sem_take(&port->draw_done, 0); /* Created available, wait for the first DRAW_DONE. */
    ret = display_set_callback(panel, draw_done, port);
    if (ret) {
        display_os_sem_deinit(&port->draw_done);
        return ret;
    }
    port->panel = panel;
    port->pixel_bytes = display_format_bytes(port->info.format);
    port->info.x_align = port->info.x_align ? port->info.x_align : 1;
    port->info.y_align = port->info.y_align ? port->info.y_align : 1;
    port->display = lv_display_create(port->info.width, port->info.height);
    if (!port->display) {
        dual_lvgl_close(index);
        return -ENOMEM;
    }
    lv_display_set_color_format(port->display, format);
    ret = configure_buffers(port, format);
    if (ret) {
        dual_lvgl_close(index);
        return ret;
    }
    lv_display_set_user_data(port->display, port);
    lv_display_set_flush_cb(port->display, flush);
    lv_display_set_flush_wait_cb(port->display, flush_wait);
    if (port->info.x_align > 1 || port->info.y_align > 1) {
        lv_display_add_event_cb(port->display, round_draw_area, LV_EVENT_INVALIDATE_AREA, port);
    }
    lv_timer_set_cb(port->display->perf_sysmon_backend.timer, sample_performance);
    return 0;
}

lv_display_t *dual_lvgl_get(unsigned index)
{
    return ports[index].display;
}

void dual_lvgl_close(unsigned index)
{
    dual_port_t *port = &ports[index];

    if (port->panel) {
        collect_draw(port, DISPLAY_OS_WAIT_FOREVER);
        int ret = display_set_callback(port->panel, NULL, NULL);
        if (ret) {
            LV_LOG_ERROR("Display %u callback removal failed (%d)", index + 1, ret);
            return;
        }
        display_os_sem_deinit(&port->draw_done);
    }
    if (port->display) {
        lv_display_delete(port->display);
    }
    kfree(port->buffers[1]);
    kfree(port->buffers[0]);
    *port = (dual_port_t){ 0 };
}

void dual_lvgl_finish(unsigned index)
{
    dual_port_t *port = &ports[index];

    collect_draw(port, DISPLAY_OS_WAIT_FOREVER);
    port->benchmark_done = true;
    if (port->errors) {
        LV_LOG_WARN("Display %u benchmark had %lu flush errors", index + 1, (unsigned long)port->errors);
    }
}

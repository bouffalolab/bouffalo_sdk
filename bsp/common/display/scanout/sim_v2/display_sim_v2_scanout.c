/**
 * @file display_sim_v2_scanout.c
 * @brief SIM v2 scanout: two ping-pong frame lists, flip and frame-end events.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "scanout/sim_v2/display_sim_v2_hw.h"
#include "display_os.h"
#include "dma_mgr.h"
#include <stddef.h>

_Static_assert(offsetof(display_sim_v2_scanout_t, base) == 0, "display_scanout_t must be the first member");

static display_sim_v2_scanout_t *to_sim(display_scanout_t *scanout)
{
    return (display_sim_v2_scanout_t *)scanout;
}

/** @brief Size of a tightly packed frame in 32-bit words. */
static uint32_t sim_frame_words(const display_video_mode_t *mode, display_format_t format)
{
    return (uint32_t)mode->width * mode->height * display_format_bytes(format) / 4u;
}

static struct bflb_dma_channel_lli_pool_s *sim_list(display_sim_v2_scanout_t *sim, int index)
{
    return &sim->cfg.lli[(uint32_t)index * sim->nodes_per_frame];
}

static int sim_init(display_scanout_t *scanout)
{
    display_sim_v2_scanout_t *sim = to_sim(scanout);

    if (!sim->cfg.lli || !sim->cfg.lli_count || (uintptr_t)sim->cfg.lli % 4u) {
        return -EINVAL;
    }
    scanout->caps = (display_scanout_caps_t){
        .flags = DISPLAY_SCANOUT_CAP_FLIP | DISPLAY_SCANOUT_CAP_VSYNC,
        .format_mask = DISPLAY_FMT_BIT(DISPLAY_FMT_RGB565) | DISPLAY_FMT_BIT(DISPLAY_FMT_RGB888) |
                       DISPLAY_FMT_BIT(DISPLAY_FMT_XRGB8888),
        .vlink_mask = DISPLAY_VLINK_BIT(DISPLAY_VLINK_DPI) | DISPLAY_VLINK_BIT(DISPLAY_VLINK_SRGB),
        .addr_align = 4,
        .size_align = 4,
    };
    sim->active_lli = -1;
    sim->opened = false;
    sim->submitted_op = DISPLAY_FRAME_OP_NONE;
    return display_sim_v2_hw_init(sim);
}

static int sim_config(display_scanout_t *scanout, const display_video_mode_t *mode, const display_scanout_cfg_t *cfg)
{
    display_sim_v2_scanout_t *sim = to_sim(scanout);
    uint32_t bpp = display_format_bytes(cfg->format);
    uint32_t words = sim_frame_words(mode, cfg->format);
    uint32_t nodes = (words + DISPLAY_SIM_V2_NODE_BYTES / 4u - 1u) / (DISPLAY_SIM_V2_NODE_BYTES / 4u);
    uint32_t data_pins = sim->cfg.pin_data_count[0] + sim->cfg.pin_data_count[1] + sim->cfg.pin_data_count[2];

    if (!mode->clock_hz || ((uint32_t)mode->width * mode->height * bpp & 3u) ||
        !nodes || nodes > UINT16_MAX) {
        return -EINVAL;
    }
    /* Packed RGB888 consumes four pixels per three 32-bit words. */
    if (cfg->format == DISPLAY_FMT_RGB888 && (mode->width & 3u)) {
        return -EINVAL;
    }
    if (mode->link == DISPLAY_VLINK_SRGB) {
        if (sim->cfg.pin_data_count[0] != 8 || data_pins != 8) {
            return -EINVAL;
        }
        if (cfg->format == DISPLAY_FMT_RGB565 && (mode->width & 1u)) {
            return -EINVAL;
        }
    } else {
        /* XRGB8888 ignores X on the wire and uses the same 24 data pins as RGB888. */
        if (data_pins != (cfg->format == DISPLAY_FMT_RGB565 ? 16u : 24u)) {
            return -EINVAL;
        }
    }
    if (sim->cfg.lli_count / nodes < 2u) {
        return -ENOMEM;
    }
    if (sim->opened) {
        display_sim_v2_hw_close(sim); /* STOPPED: no list can be running */
        sim->opened = false;
    }
    /* FIRST prepares its DMA list before starting output. */
    sim->nodes_per_frame = (uint16_t)nodes;
    sim->active_lli = -1;
    sim->submitted_op = DISPLAY_FRAME_OP_NONE;
    return 0;
}

/** @brief Build the idle group before publishing a ready operation under a short IRQ guard. */
static int sim_flip(display_scanout_t *scanout, const display_fb_t *fb)
{
    display_sim_v2_scanout_t *sim = to_sim(scanout);
    display_frame_op_t op = scanout->pending_op;
    uintptr_t flags;
    int index = 0;
    int ret;

    if (fb) {
        index = op == DISPLAY_FRAME_OP_FIRST ? 0 : sim->active_lli ^ 1;
        /* Core pending excludes another submission. Until publication an IRQ only repeats the active list. */
        display_sim_v2_hw_build_list(sim, sim_list(sim, index),
                                     fb->data, sim_frame_words(&scanout->mode, scanout->cfg.format));
        if (!sim->opened) {
            ret = display_sim_v2_hw_open(sim, &scanout->mode);
            if (ret) {
                return ret;
            }
            sim->opened = true;
        }
    }
    flags = display_os_irq_save();
    sim->submitted_op = op; /* The descriptor clean has completed; never use core pending as a ready flag. */
    if (op == DISPLAY_FRAME_OP_FIRST) {
        sim->active_lli = (int8_t)index;
        display_sim_v2_hw_run(sim, sim_list(sim, index));
    }
    display_os_irq_restore(flags);
    return 0;
}

static int sim_deinit(display_scanout_t *scanout)
{
    display_sim_v2_scanout_t *sim = to_sim(scanout);
    uintptr_t flags = display_os_irq_save();

    sim->active_lli = -1;
    sim->submitted_op = DISPLAY_FRAME_OP_NONE;
    display_os_irq_restore(flags);
    if (sim->opened) {
        display_sim_v2_hw_close(sim);
        sim->opened = false;
    }
    if (sim->dma) {
        int ret = dma_mgr_release_timeout(sim->dma, 100000U);
        if (ret < 0) {
            return ret;
        }
        sim->dma = NULL;
    }
    return 0;
}

void display_sim_v2_frame_end(display_sim_v2_scanout_t *sim)
{
    display_scanout_t *scanout = &sim->base;
    display_frame_op_t op;
    display_event_type_t event;
    uintptr_t flags = display_os_irq_save();

    if (!sim->opened || sim->active_lli < 0) {
        display_os_irq_restore(flags);
        return; /* no first frame, or stale interrupt after close */
    }
    op = sim->submitted_op;
    if (op == DISPLAY_FRAME_OP_LAST) {
        sim->active_lli = -1;
        sim->submitted_op = DISPLAY_FRAME_OP_NONE;
        sim->opened = false;
        display_os_irq_restore(flags);
        display_sim_v2_hw_close(sim);
        display_scanout_on_event(scanout, DISPLAY_EVT_FB_LAST);
        return;
    }
    if (op == DISPLAY_FRAME_OP_FLIP) {
        sim->active_lli ^= 1;
    }
    display_sim_v2_hw_run(sim, sim_list(sim, sim->active_lli));
    sim->submitted_op = DISPLAY_FRAME_OP_NONE;
    if (op == DISPLAY_FRAME_OP_FIRST) {
        event = DISPLAY_EVT_FB_FIRST;
    } else if (op == DISPLAY_FRAME_OP_FLIP) {
        event = DISPLAY_EVT_FB_RETIRED;
    } else {
        event = DISPLAY_EVT_VSYNC;
    }
    display_os_irq_restore(flags);
    /* State is ready before notification, so callbacks may prepare the next idle list. */
    display_scanout_on_event(scanout, event);
}

const display_scanout_ops_t display_sim_v2_scanout_ops = {
    .init = sim_init,
    .config = sim_config,
    .flip = sim_flip,
    .deinit = sim_deinit,
};

/**
 * @file display_sim_v2_hw.c
 * @brief SIM v2 DMA setup for pixel output on GPIOs.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "scanout/sim_v2/display_sim_v2_hw.h"
#include "display_os.h"
#include "dma_mgr.h"
#include "hardware/dma_reg.h"

#define SIM_V2_CLOCK_MAX_HZ               80000000u
#define SIM_V2_DPI_MULTI_GROUP_MAX_HZ     40000000u
#define SIM_V2_DPI_RGB888_GENERIC_MAX_HZ  20000000u

#define SIM_V2_DPI_FORMAT_RGB565          0
#define SIM_V2_DPI_FORMAT_RGB888          1
#define SIM_V2_DPI_FORMAT_XRGB8888        4

#define SIM_V2_SRGB_FORMAT_RGB565_3CYCLE  6
#define SIM_V2_SRGB_FORMAT_RGB888         2
#define SIM_V2_SRGB_FORMAT_XRGB8888       4

/* Keep field types and order in sync with the corresponding init functions. */
typedef struct sim_v2_dpi {
    uint32_t mem;
    uint8_t clk_freq;
    uint8_t format;
    uint8_t dma_enable;
    uint8_t reserved;
    uint8_t pin_data_start[3];
    uint8_t pin_data_count[3];
    uint8_t pin_pclk;
    uint8_t pin_vsync;
    uint8_t pin_hsync;
    uint8_t pin_de;
    uint8_t level_pclk;
    uint8_t level_vsync;
    uint8_t level_hsync;
    uint8_t level_de;
    uint16_t hsync;
    uint16_t hbp;
    uint16_t hfp;
    uint16_t vsync;
    uint16_t vbp;
    uint16_t vfp;
    uint16_t width;
    uint16_t height;
} sim_v2_dpi_t;

typedef struct sim_v2_srgb {
    uint32_t mem;
    uint8_t format;
    uint8_t clk_freq;
    uint8_t dma_enable;
    uint8_t reserved;
    uint8_t pin_data_start;
    uint8_t pin_clk;
    uint8_t pin_vsync;
    uint8_t pin_hsync;
    uint8_t pin_de;
    uint8_t level_clk;
    uint8_t level_vsync;
    uint8_t level_hsync;
    uint8_t level_de;
    uint16_t hsync;
    uint16_t hbp;
    uint16_t hfp;
    uint16_t vsync;
    uint16_t vbp;
    uint16_t vfp;
    uint16_t width;
    uint16_t height;
} sim_v2_srgb_t;

extern struct bflb_device_s *sim_v2_device_get(void);
extern void sim_v2_get_tx_dma(uint32_t *dst_addr, uint32_t *dst_req);
extern void sim_v2_clock_set(uint8_t enable, uint8_t src, uint8_t div);
extern int sim_v2_dpi_init(struct bflb_device_s *dev, sim_v2_dpi_t *dpi);
extern void sim_v2_dpi_deinit(struct bflb_device_s *dev);
extern int sim_v2_srgb_init(struct bflb_device_s *dev, sim_v2_srgb_t *srgb);
extern void sim_v2_srgb_deinit(struct bflb_device_s *dev);

static int sim_v2_clock_select(uint32_t clock_hz, uint32_t max_clock_hz)
{
    /* Pixel periods in clock ID order, fastest first. */
    static const uint8_t periods[] = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 16, 20, 32, 40, 80 };
    uint32_t limit_hz = clock_hz < max_clock_hz ? clock_hz : max_clock_hz;

    for (uint8_t clock = 0; clock < sizeof(periods) / sizeof(periods[0]); clock++) {
        uint32_t period = periods[clock];
        /* Round the actual rate up to whole Hz before comparing it to the limit. */
        uint32_t hz = (160000000u + period - 1u) / period;

        if (hz <= limit_hz) {
            return clock;
        }
    }
    return -ENOTSUP;
}

static void sim_v2_node_init(struct bflb_dma_channel_lli_pool_s *node)
{
    node->control.WORD = 0;
    node->control.bits.SBSize = DMA_BURST_INCR16;
    node->control.bits.dst_min_mode = 0;
    node->control.bits.DBSize = DMA_BURST_INCR16;
    node->control.bits.dst_add_mode = 0;
    node->control.bits.SWidth = DMA_DATA_WIDTH_32BIT;
    node->control.bits.DWidth = DMA_DATA_WIDTH_32BIT;
    node->control.bits.fix_cnt = 0;
    node->control.bits.SI = DMA_ADDR_INCREMENT_ENABLE;
    node->control.bits.DI = DMA_ADDR_INCREMENT_DISABLE;
    node->control.bits.I = 0;
    node->nextlli = 0;
}

static void sim_v2_release_pins(const display_sim_v2_cfg_t *cfg)
{
    if (cfg->pins_deinit) {
        cfg->pins_deinit();
    }
}

static void sim_v2_dma_irq(void *arg)
{
    display_sim_v2_frame_end(arg);
}

int display_sim_v2_hw_init(display_sim_v2_scanout_t *sim)
{
    /* INCR16 with 32-bit transfers requires a 64-byte burst. */
    const dma_mgr_request_t request = {
        .flags = DMA_MGR_FLAG_MANDATORY_PERFORMANCE,
        .performance = DMA_MGR_PERF_64B,
    };

    sim_v2_get_tx_dma(&sim->dma_dst_addr, &sim->dma_dst_req);
    return dma_mgr_request(&request, &sim->dma);
}

static int sim_v2_open_dpi(display_sim_v2_scanout_t *sim, const display_video_mode_t *mode)
{
    static const uint8_t formats[DISPLAY_FMT_COUNT] = {
        [DISPLAY_FMT_RGB565] = SIM_V2_DPI_FORMAT_RGB565,
        [DISPLAY_FMT_RGB888] = SIM_V2_DPI_FORMAT_RGB888,
        [DISPLAY_FMT_XRGB8888] = SIM_V2_DPI_FORMAT_XRGB8888,
    };
    const uint8_t *count = sim->cfg.pin_data_count;
    uint8_t groups = !!count[0] + !!count[1] + !!count[2];
    bool rgb888_fixed_groups = count[0] == 8 && count[1] == 8 && count[2] == 8;
    uint32_t max_clock_hz = SIM_V2_CLOCK_MAX_HZ;

    if (sim->base.cfg.format == DISPLAY_FMT_RGB888 && !rgb888_fixed_groups) {
        /* The generic RGB888 path can need an extra shift for groups wider than 16 pins. */
        max_clock_hz = SIM_V2_DPI_RGB888_GENERIC_MAX_HZ;
    } else if (groups > 1) {
        max_clock_hz = SIM_V2_DPI_MULTI_GROUP_MAX_HZ;
    }

    int clock = sim_v2_clock_select(mode->clock_hz, max_clock_hz);
    if (clock < 0) {
        return clock;
    }

    sim_v2_dpi_t dpi = {
        .mem = 0,
        .clk_freq = (uint8_t)clock,
        .format = formats[sim->base.cfg.format],
        .dma_enable = 1,
        .width = mode->width,
        .height = mode->height,
        .hsync = mode->hsw,
        .hbp = mode->hbp,
        .hfp = mode->hfp,
        .vsync = mode->vsw,
        .vbp = mode->vbp,
        .vfp = mode->vfp,
        .pin_data_start = { sim->cfg.pin_data_start[0],
                            sim->cfg.pin_data_start[1],
                            sim->cfg.pin_data_start[2] },
        .pin_data_count = { count[0], count[1], count[2] },
        .pin_pclk = sim->cfg.pin_pclk,
        .pin_hsync = sim->cfg.pin_hsync,
        .pin_vsync = sim->cfg.pin_vsync,
        .pin_de = sim->cfg.pin_de,
        .level_pclk = mode->pclk_invert, /* Default falling edge; inverted selects rising edge. */
        .level_hsync = mode->hsync_invert,
        .level_vsync = mode->vsync_invert,
        .level_de = !mode->de_invert,
    };

    return sim_v2_dpi_init(sim->dev, &dpi);
}

static int sim_v2_open_srgb(display_sim_v2_scanout_t *sim, const display_video_mode_t *mode)
{
    static const uint8_t formats[DISPLAY_FMT_COUNT] = {
        [DISPLAY_FMT_RGB565] = SIM_V2_SRGB_FORMAT_RGB565_3CYCLE,
        [DISPLAY_FMT_RGB888] = SIM_V2_SRGB_FORMAT_RGB888,
        [DISPLAY_FMT_XRGB8888] = SIM_V2_SRGB_FORMAT_XRGB8888,
    };
    int clock = sim_v2_clock_select(mode->clock_hz, SIM_V2_CLOCK_MAX_HZ);
    if (clock < 0) {
        return clock;
    }

    sim_v2_srgb_t srgb = {
        .mem = 0,
        .format = formats[sim->base.cfg.format],
        .clk_freq = (uint8_t)clock,
        .dma_enable = 1,
        .pin_data_start = sim->cfg.pin_data_start[0],
        .pin_clk = sim->cfg.pin_pclk,
        .pin_vsync = sim->cfg.pin_vsync,
        .pin_hsync = sim->cfg.pin_hsync,
        .pin_de = sim->cfg.pin_de,
        .level_clk = mode->pclk_invert,
        .level_vsync = mode->vsync_invert,
        .level_hsync = mode->hsync_invert,
        .level_de = !mode->de_invert,
        .hsync = mode->hsw,
        .hbp = mode->hbp,
        .hfp = mode->hfp,
        .vsync = mode->vsw,
        .vbp = mode->vbp,
        .vfp = mode->vfp,
        .width = mode->width,
        .height = mode->height,
    };

    return sim_v2_srgb_init(sim->dev, &srgb);
}

int display_sim_v2_hw_open(display_sim_v2_scanout_t *sim, const display_video_mode_t *mode)
{
    struct bflb_dma_channel_config_s tx = {
        .direction = DMA_MEMORY_TO_PERIPH,
        .src_req = DMA_REQUEST_NONE,
        .dst_req = sim->dma_dst_req,
        .src_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .src_burst_count = DMA_BURST_INCR16,
        .dst_burst_count = DMA_BURST_INCR16,
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
    };
    int ret;

    sim->dev = sim_v2_device_get();
    if (!sim->dev) {
        return -ENODEV;
    }

    if (sim->cfg.pins_init) {
        sim->cfg.pins_init();
    }
    sim_v2_clock_set(1, 0, 0);
    if (mode->link == DISPLAY_VLINK_SRGB) {
        ret = sim_v2_open_srgb(sim, mode);
    } else {
        ret = sim_v2_open_dpi(sim, mode);
    }
    if (ret) {
        sim_v2_release_pins(&sim->cfg);
        return -ENOTSUP;
    }

    bflb_dma_channel_init(sim->dma, &tx);
    bflb_dma_channel_irq_attach(sim->dma, sim_v2_dma_irq, sim);
    return 0;
}

void display_sim_v2_hw_build_list(const display_sim_v2_scanout_t *sim, struct bflb_dma_channel_lli_pool_s *nodes, const void *frame, uint32_t words)
{
    const uint32_t node_words = DISPLAY_SIM_V2_NODE_BYTES / 4u;
    const uint16_t count = sim->nodes_per_frame;

    for (uint16_t i = 0; i < count; i++) {
        uint32_t done = (uint32_t)i * node_words;

        sim_v2_node_init(&nodes[i]);
        nodes[i].src_addr = (uint32_t)(uintptr_t)frame + done * 4u;
        nodes[i].dst_addr = sim->dma_dst_addr;
        nodes[i].control.bits.TransferSize = (words - done) > node_words ? node_words : (words - done);
        nodes[i].control.bits.I = i + 1u == count;
        nodes[i].nextlli = i + 1u < count ? (uint32_t)(uintptr_t)&nodes[i + 1] : 0;
    }
    display_os_dcache_clean(nodes, sizeof(nodes[0]) * count);
}

void display_sim_v2_hw_run(display_sim_v2_scanout_t *sim, const struct bflb_dma_channel_lli_pool_s *nodes)
{
    uint32_t base = sim->dma->reg_base;

    bflb_dma_channel_stop(sim->dma);
    putreg32(nodes->src_addr, base + DMA_CxSRCADDR_OFFSET);
    putreg32(nodes->dst_addr, base + DMA_CxDSTADDR_OFFSET);
    putreg32(nodes->nextlli, base + DMA_CxLLI_OFFSET);
    putreg32(nodes->control.WORD, base + DMA_CxCONTROL_OFFSET);
    bflb_dma_channel_start(sim->dma);
}

void display_sim_v2_hw_close(display_sim_v2_scanout_t *sim)
{
    uintptr_t flags = display_os_irq_save();

    /* LHAL detaches the handler before masking: exclude the shared DMA ISR until this channel is quiet. */
    bflb_dma_channel_stop(sim->dma);
    bflb_dma_channel_tcint_mask(sim->dma, true);
    bflb_dma_channel_tcint_clear(sim->dma);
    bflb_dma_channel_irq_detach(sim->dma);
    if (sim->dev) {
        if (sim->base.mode.link == DISPLAY_VLINK_SRGB) {
            sim_v2_srgb_deinit(sim->dev);
        } else {
            sim_v2_dpi_deinit(sim->dev);
        }
        sim->dev = NULL;
    }
    display_os_irq_restore(flags);
    sim_v2_release_pins(&sim->cfg);
}

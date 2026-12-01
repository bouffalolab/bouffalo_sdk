/**
 * @file display_sim_v2_scanout.h
 * @brief DMA-backed frame output on GPIOs.
 *
 * One owner submits tightly packed frames aligned to 32-bit words. RGB888
 * widths must be a multiple of four pixels. Serial RGB565 widths must be even.
 * Frame events follow DMA completion. RETIRED releases the previous buffer.
 * Submitting NULL stops output at frame end and LAST releases the final buffer.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef DISPLAY_SIM_V2_SCANOUT_H
#define DISPLAY_SIM_V2_SCANOUT_H

#include "scanout/display_scanout_driver.h"
#include "bflb_dma.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup DISPLAY
 * @{ */
/** @defgroup DISPLAY_SCANOUT_SIM_V2 SIM v2 scanout backend
 * @{ */

/**
 * @brief Wiring and DMA resources. Three data groups carry pixel bits from low
 * to high; each group uses consecutive GPIOs. Zero pins skips a group.
 * SRGB uses eight consecutive pins in group 0; groups 1 and 2 are unused.
 * Signal inversion is supplied by display_video_mode_t.
 * The board configures the GPIO mux through the callbacks or before starting scanout.
 */
typedef struct {
    struct bflb_dma_channel_lli_pool_s *lli; /**< Two consecutive groups of DMA nodes, 16 bytes per node */
    uint16_t lli_count;                    /**< At least twice the nodes per frame; extra nodes are unused */
    uint8_t pin_pclk;                      /**< PCLK pin */
    uint8_t pin_hsync;                     /**< HSYNC pin */
    uint8_t pin_vsync;                     /**< VSYNC pin */
    uint8_t pin_de;                        /**< DE pin */
    uint8_t pin_data_start[3];             /**< Groups carry pixel bits from low to high */
    uint8_t pin_data_count[3];             /**< RGB: 16/24 pins; SRGB: {8, 0, 0}; zero skips a group */
    void (*pins_init)(void);               /**< Optional board pin mux before scanout starts */
    void (*pins_deinit)(void);             /**< Optional ISR-safe release after scanout stops */
} display_sim_v2_cfg_t;

/** @brief SIM v2 scanout object; state is private to the backend. */
typedef struct {
    display_scanout_t base; /**< Must be first */
    display_sim_v2_cfg_t cfg;
    struct bflb_device_s *dma;
    struct bflb_device_s *dev;
    uint32_t dma_dst_addr;
    uint32_t dma_dst_req;
    uint16_t nodes_per_frame;
    int8_t active_lli; /**< Active group 0/1, or -1 before FIRST / after LAST */
    bool opened;
    volatile display_frame_op_t submitted_op; /**< Ready operation, published only after the idle group is built */
} display_sim_v2_scanout_t;

extern const display_scanout_ops_t display_sim_v2_scanout_ops;

/**
 * @brief Static definition. Each of the two groups needs
 * ceil(width * height * bytes_per_pixel / 16128) nodes. Frame storage is supplied by flip.
 * @param _format memory format; RGB565, RGB888 or XRGB8888
 * @param ... Designated initializers of display_sim_v2_cfg_t.
 */
#define DISPLAY_SIM_V2_SCANOUT(_format, ...)                                                     \
    {                                                                                          \
        .base = DISPLAY_SCANOUT_BASE(&display_sim_v2_scanout_ops, .format = (_format)),           \
        .cfg = { __VA_ARGS__ }                                                                 \
    }

/** @} */
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* DISPLAY_SIM_V2_SCANOUT_H */

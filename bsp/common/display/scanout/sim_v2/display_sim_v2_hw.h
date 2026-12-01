/**
 * @file display_sim_v2_hw.h
 * @brief DMA and GPIO setup for SIM v2 scanout.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef DISPLAY_SIM_V2_HW_H
#define DISPLAY_SIM_V2_HW_H

#include "scanout/sim_v2/display_sim_v2_scanout.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Bytes of one DMA node (32-bit words, the transfer size field limits it to 4032 words). */
#define DISPLAY_SIM_V2_NODE_BYTES (4032u * 4u)

/**
 * @brief Acquire a DMA channel for 32-bit INCR16 transfers.
 *
 * @param [in,out] sim SIM v2 scanout
 * @retval 0 success
 * @return A negative errno from dma_mgr_request() on failure.
 */
int display_sim_v2_hw_init(display_sim_v2_scanout_t *sim);

/**
 * @brief Configure the pins, output timing and DMA channel. Frame reads start in display_sim_v2_hw_run().
 *
 * @param [in,out] sim  SIM v2 scanout
 * @param [in]     mode video timing and pixel clock
 * @retval 0 success
 * @retval -ENODEV device unavailable
 * @retval -ENOTSUP unsupported output configuration
 */
int display_sim_v2_hw_open(display_sim_v2_scanout_t *sim, const display_video_mode_t *mode);

/**
 * @brief Build the nodes of one list for a frame: visible pixels only, with an interrupt on the final node.
 *
 * @param [in]  sim SIM v2 scanout
 * @param [out] nodes first node of the idle list; the cache of the nodes is cleaned
 * @param [in]  frame frame the list reads
 * @param [in]  words size of the frame in 32-bit words
 */
void display_sim_v2_hw_build_list(const display_sim_v2_scanout_t *sim, struct bflb_dma_channel_lli_pool_s *nodes,
                                  const void *frame, uint32_t words);

/**
 * @brief (Re)start the channel with a list: stop, load the first node into the channel registers, start.
 *
 * @param [in,out] sim   SIM v2 scanout
 * @param [in]     nodes first node of the list to send
 */
void display_sim_v2_hw_run(display_sim_v2_scanout_t *sim, const struct bflb_dma_channel_lli_pool_s *nodes);

/**
 * @brief Stop frame output and release the pins and interrupt.
 *
 * @param [in,out] sim SIM v2 scanout
 */
void display_sim_v2_hw_close(display_sim_v2_scanout_t *sim);

/**
 * @brief Frame-end interrupt of the channel; implemented by the scanout logic, called by the hardware layer.
 *
 * @param [in,out] sim SIM v2 scanout
 */
void display_sim_v2_frame_end(display_sim_v2_scanout_t *sim);

#ifdef __cplusplus
}
#endif

#endif /* DISPLAY_SIM_V2_HW_H */

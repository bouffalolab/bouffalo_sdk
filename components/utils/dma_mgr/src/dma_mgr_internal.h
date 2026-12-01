#ifndef DMA_MGR_INTERNAL_H
#define DMA_MGR_INTERNAL_H

#include "dma_mgr.h"

#if defined(BL618DG)
#define DMA_MGR_INSTANCE_COUNT     3
#define DMA_MGR_DMA0_CHANNEL_COUNT 8
#define DMA_MGR_DMA1_CHANNEL_COUNT 8
#define DMA_MGR_DMA2_CHANNEL_COUNT 4
#define DMA_MGR_CHANNEL_COUNT      (DMA_MGR_DMA0_CHANNEL_COUNT + DMA_MGR_DMA1_CHANNEL_COUNT + DMA_MGR_DMA2_CHANNEL_COUNT)
#elif defined(BL602) || defined(BL616) || defined(BL702L)
#define DMA_MGR_INSTANCE_COUNT     1
#define DMA_MGR_DMA0_CHANNEL_COUNT 4
#define DMA_MGR_CHANNEL_COUNT      DMA_MGR_DMA0_CHANNEL_COUNT
#else
#define DMA_MGR_INSTANCE_COUNT     1
#define DMA_MGR_DMA0_CHANNEL_COUNT 8
#define DMA_MGR_CHANNEL_COUNT      DMA_MGR_DMA0_CHANNEL_COUNT
#endif

struct dma_mgr_channel_desc {
    const char *name;
    uint8_t instance;
    uint8_t channel;
    uint8_t burst_bytes;
};

struct dma_mgr_route_desc {
    dma_mgr_periph_t periph;
    uint32_t reg_base;
    uint32_t fifo_addr;
    uint8_t dev_type;
    uint8_t event;
    uint8_t device_idx;
    uint8_t instance_mask;
    uint8_t request_id;
};

extern const struct dma_mgr_channel_desc dma_mgr_channels[DMA_MGR_CHANNEL_COUNT];
extern const struct dma_mgr_route_desc dma_mgr_routes[];
extern const uint32_t dma_mgr_route_count;

bool dma_mgr_platform_active(struct bflb_device_s *device);
void dma_mgr_platform_reset_idle(struct bflb_device_s *device);
bool dma_mgr_platform_owned(uint8_t instance);
bool dma_mgr_platform_reserved(uint8_t instance, uint8_t channel);
/* Call with local interrupts saved; does not allocate or change request routing. */
void dma_mgr_platform_clock_enable(uint8_t instance, uint8_t channel);
uint32_t dma_mgr_platform_prepare(const struct dma_mgr_channel_desc *channel, const struct dma_mgr_route_desc *route);
void dma_mgr_platform_restore(const struct dma_mgr_route_desc *route, uint32_t saved);

#endif

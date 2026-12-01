#include "dma_mgr_internal.h"
#include "bflb_mtimer.h"

struct dma_allocation {
    struct bflb_device_s *device;
    const struct dma_mgr_route_desc *route;
    uint32_t saved_route;
    bool allocated;
};

static struct dma_allocation allocations[DMA_MGR_CHANNEL_COUNT];

_Static_assert(DMA_MGR_PERIPH_COUNT <= 64, "DMA peripheral mask must hold all logical requests");

static dma_mgr_performance_t dma_performance(const struct dma_mgr_channel_desc *channel)
{
    return channel->burst_bytes;
}

int dma_mgr_get_caps(const struct bflb_device_s *dma, dma_mgr_caps_t *caps)
{
    if (!dma || !caps) {
        return -EINVAL;
    }
    if (dma->dev_type != BFLB_DEVICE_TYPE_DMA) {
        return -ENOTSUP;
    }
    for (uint32_t i = 0; i < DMA_MGR_CHANNEL_COUNT; i++) {
        const struct dma_mgr_channel_desc *channel = &dma_mgr_channels[i];
        if (channel->instance != dma->idx || channel->channel != dma->sub_idx) {
            continue;
        }
        *caps = (dma_mgr_caps_t){
            .width_mask = 0x07,
            .burst_mask = 0x0f,
            .max_burst_bytes = channel->burst_bytes,
            .max_performance = dma_performance(channel),
            .periph_mask = UINT64_C(1) << DMA_MGR_PERIPH_NONE,
        };
#if defined(BL618DG)
        if (channel->instance == 1) {
            caps->width_mask |= 1U << DMA_DATA_WIDTH_64BIT;
        }
#endif
        for (uint32_t j = 0; j < dma_mgr_route_count; j++) {
            if (dma_mgr_routes[j].instance_mask & (1U << dma->idx)) {
                caps->periph_mask |= UINT64_C(1) << dma_mgr_routes[j].periph;
            }
        }
        return 0;
    }
    return -ENODEV;
}

static const struct dma_mgr_route_desc *dma_find_route(const struct bflb_device_s *periph, uint8_t event)
{
    for (uint32_t i = 0; i < dma_mgr_route_count; i++) {
        const struct dma_mgr_route_desc *route = &dma_mgr_routes[i];
        if (route->dev_type == periph->dev_type && route->reg_base == periph->reg_base && route->event == event &&
            (route->device_idx == UINT8_MAX || route->device_idx == periph->idx)) {
            return route;
        }
    }
    return NULL;
}

static int dma_score(const dma_mgr_request_t *request, const struct dma_mgr_channel_desc *channel)
{
    int score = 0;

    if ((request->flags & DMA_MGR_FLAG_OPTIONAL_INSTANCE) && channel->instance == request->dma_id) {
        score += 1024;
    }

    if ((request->flags & DMA_MGR_FLAG_OPTIONAL_CHANNEL) && channel->channel == request->channel_id) {
        score += 512;
    }

    if ((request->flags & DMA_MGR_FLAG_OPTIONAL_PERFORMANCE) && request->performance != DMA_MGR_PERF_ANY) {
        if (dma_performance(channel) <= request->performance) {
            score += 256;
        }
        score += channel->burst_bytes;
    } else {
        /* Keep scarce large-burst channels available for callers needing them. */
        score -= channel->burst_bytes;
    }
    return score;
}

int dma_mgr_request(const dma_mgr_request_t *request, struct bflb_device_s **dma)
{
    const uint16_t valid_flags = DMA_MGR_FLAG_MANDATORY_INSTANCE | DMA_MGR_FLAG_OPTIONAL_INSTANCE |
                                 DMA_MGR_FLAG_MANDATORY_CHANNEL | DMA_MGR_FLAG_OPTIONAL_CHANNEL |
                                 DMA_MGR_FLAG_MANDATORY_PERFORMANCE | DMA_MGR_FLAG_OPTIONAL_PERFORMANCE;
    const struct dma_mgr_route_desc *route = NULL;
    bool compatible = false;
    bool owned = false;
    int best = -1;
    int best_score = 0;
    uintptr_t flags;

    if (dma == NULL) {
        return -EINVAL;
    }
    *dma = NULL;
    if (request == NULL || (request->flags & ~valid_flags) || request->event > DMA_MGR_EVENT_TRIGGER ||
        ((request->periph == NULL) != (request->event == DMA_MGR_EVENT_NONE))) {
        return -EINVAL;
    }
    if (((request->flags & DMA_MGR_FLAG_MANDATORY_INSTANCE) && (request->flags & DMA_MGR_FLAG_OPTIONAL_INSTANCE)) ||
        ((request->flags & DMA_MGR_FLAG_MANDATORY_CHANNEL) && (request->flags & DMA_MGR_FLAG_OPTIONAL_CHANNEL)) ||
        ((request->flags & DMA_MGR_FLAG_MANDATORY_PERFORMANCE) &&
         (request->flags & DMA_MGR_FLAG_OPTIONAL_PERFORMANCE))) {
        return -EINVAL;
    }
    if ((request->flags & (DMA_MGR_FLAG_MANDATORY_PERFORMANCE | DMA_MGR_FLAG_OPTIONAL_PERFORMANCE)) &&
        request->performance != DMA_MGR_PERF_ANY && request->performance != DMA_MGR_PERF_16B &&
        request->performance != DMA_MGR_PERF_32B && request->performance != DMA_MGR_PERF_64B &&
        request->performance != DMA_MGR_PERF_128B) {
        return -EINVAL;
    }
    if ((request->flags & DMA_MGR_FLAG_MANDATORY_INSTANCE) && request->dma_id >= DMA_MGR_INSTANCE_COUNT) {
        return -ENODEV;
    }
    if (request->periph != NULL) {
        route = dma_find_route(request->periph, request->event);
        if (route == NULL) {
            return -ENOTSUP;
        }
    }

    /* Local IRQ exclusion relies on one firmware owner per instance. */
    flags = bflb_irq_save();
    for (uint32_t i = 0; i < DMA_MGR_CHANNEL_COUNT; i++) {
        const struct dma_mgr_channel_desc *channel = &dma_mgr_channels[i];
        struct dma_allocation *allocation = &allocations[i];
        int score;

        if ((route && !(route->instance_mask & (1U << channel->instance))) ||
            ((request->flags & DMA_MGR_FLAG_MANDATORY_INSTANCE) && channel->instance != request->dma_id) ||
            ((request->flags & DMA_MGR_FLAG_MANDATORY_CHANNEL) && channel->channel != request->channel_id) ||
            ((request->flags & DMA_MGR_FLAG_MANDATORY_PERFORMANCE) &&
             dma_performance(channel) < request->performance)) {
            continue;
        }
        compatible = true;
        if (!dma_mgr_platform_owned(channel->instance) ||
            dma_mgr_platform_reserved(channel->instance, channel->channel)) {
            continue;
        }
        owned = true;
        if (allocation->allocated) {
            continue;
        }
        if (allocation->device == NULL) {
            allocation->device = bflb_device_get_by_name(channel->name);
        }
        if (allocation->device == NULL) {
            continue;
        }
        /* A gated channel must be clocked before reading its busy state. */
        (void)dma_mgr_platform_prepare(channel, NULL);
        if (dma_mgr_platform_active(allocation->device)) {
            continue;
        }
        score = dma_score(request, channel);
        if (best < 0 || score > best_score) {
            best = (int)i;
            best_score = score;
        }
    }

    if (best >= 0 && route) {
        for (uint32_t i = 0; i < DMA_MGR_CHANNEL_COUNT; i++) {
            if (allocations[i].allocated && allocations[i].route == route) {
                best = -1;
                break;
            }
        }
    }
    if (best >= 0) {
        struct dma_allocation *allocation = &allocations[best];

        dma_mgr_platform_reset_idle(allocation->device);
        allocation->saved_route = dma_mgr_platform_prepare(&dma_mgr_channels[best], route);
        allocation->route = route;
        allocation->allocated = true;
        *dma = allocation->device;
    }
    bflb_irq_restore(flags);

    if (best >= 0) {
        return 0;
    }
    return !compatible ? -ENOTSUP : !owned ? -EACCES : -EBUSY;
}

int dma_mgr_get_periph_info(const struct bflb_device_s *dma, dma_mgr_periph_info_t *info)
{
    if (!dma || !info) {
        return -EINVAL;
    }
    *info = (dma_mgr_periph_info_t){ 0 };
    uintptr_t flags = bflb_irq_save();
    for (uint32_t i = 0; i < DMA_MGR_CHANNEL_COUNT; i++) {
        const struct dma_allocation *allocation = &allocations[i];
        if (!allocation->allocated || allocation->device != dma) {
            continue;
        }
        if (!allocation->route) {
            bflb_irq_restore(flags);
            return -ENOTSUP;
        }
        info->request_id = allocation->route->request_id;
        info->fifo_addr = allocation->route->fifo_addr;
        bflb_irq_restore(flags);
        return 0;
    }
    bflb_irq_restore(flags);
    return -EINVAL;
}

int dma_mgr_release(struct bflb_device_s *dma)
{
    uintptr_t flags;

    if (dma == NULL) {
        return -EINVAL;
    }
    flags = bflb_irq_save();
    for (uint32_t i = 0; i < DMA_MGR_CHANNEL_COUNT; i++) {
        struct dma_allocation *allocation = &allocations[i];

        if (!allocation->allocated || allocation->device != dma) {
            continue;
        }
        if (dma_mgr_platform_active(dma)) {
            bflb_irq_restore(flags);
            return -EBUSY;
        }
        dma_mgr_platform_reset_idle(dma);
        dma_mgr_platform_restore(allocation->route, allocation->saved_route);
        allocation->route = NULL;
        allocation->allocated = false;
        bflb_irq_restore(flags);
        return 0;
    }
    bflb_irq_restore(flags);
    return -EINVAL;
}

int dma_mgr_release_timeout(struct bflb_device_s *dma, uint32_t timeout_us)
{
    int ret = dma_mgr_release(dma);
    if (ret != -EBUSY || timeout_us == 0) {
        return ret;
    }

    uint64_t start = bflb_mtimer_get_time_us();
    do {
        ret = dma_mgr_release(dma);
        if (ret != -EBUSY) {
            return ret;
        }
    } while (bflb_mtimer_get_time_us() - start < timeout_us);

    return -ETIMEDOUT;
}

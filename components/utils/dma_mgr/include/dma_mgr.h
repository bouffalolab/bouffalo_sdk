#ifndef DMA_MGR_H
#define DMA_MGR_H

#include "bflb_dma.h"

/* Stable peripheral identifiers for channel capability masks. */
typedef uint32_t dma_mgr_periph_t;

#define DMA_MGR_PERIPH_NONE           0U
#define DMA_MGR_PERIPH_UART0_RX       1U
#define DMA_MGR_PERIPH_UART0_TX       2U
#define DMA_MGR_PERIPH_UART1_RX       3U
#define DMA_MGR_PERIPH_UART1_TX       4U
#define DMA_MGR_PERIPH_UART2_RX       5U
#define DMA_MGR_PERIPH_UART2_TX       6U
#define DMA_MGR_PERIPH_UART3_RX       7U
#define DMA_MGR_PERIPH_UART3_TX       8U
#define DMA_MGR_PERIPH_I2C0_RX        9U
#define DMA_MGR_PERIPH_I2C0_TX        10U
#define DMA_MGR_PERIPH_I2C1_RX        11U
#define DMA_MGR_PERIPH_I2C1_TX        12U
#define DMA_MGR_PERIPH_I2C2_RX        13U
#define DMA_MGR_PERIPH_I2C2_TX        14U
#define DMA_MGR_PERIPH_SPI0_RX        15U
#define DMA_MGR_PERIPH_SPI0_TX        16U
#define DMA_MGR_PERIPH_SPI1_RX        17U
#define DMA_MGR_PERIPH_SPI1_TX        18U
#define DMA_MGR_PERIPH_SPI2_RX        19U
#define DMA_MGR_PERIPH_SPI2_TX        20U
#define DMA_MGR_PERIPH_SPI3_RX        21U
#define DMA_MGR_PERIPH_SPI3_TX        22U
#define DMA_MGR_PERIPH_I2S0_RX        23U
#define DMA_MGR_PERIPH_I2S0_TX        24U
#define DMA_MGR_PERIPH_ADC0_RX        25U
#define DMA_MGR_PERIPH_ADC1_RX        26U
#define DMA_MGR_PERIPH_ADC0_INJECT_RX 27U
#define DMA_MGR_PERIPH_DAC0_TX        28U
#define DMA_MGR_PERIPH_AUADC0_RX      29U
#define DMA_MGR_PERIPH_AUDAC0_TX      30U
#define DMA_MGR_PERIPH_DBI0_TX        31U
#define DMA_MGR_PERIPH_DSI0_RX        32U
#define DMA_MGR_PERIPH_DSI0_TX        33U
#define DMA_MGR_PERIPH_WO0_TX         34U
#define DMA_MGR_PERIPH_IR0_TX         35U
#define DMA_MGR_PERIPH_TIMER0         36U
#define DMA_MGR_PERIPH_TIMER1         37U
#define DMA_MGR_PERIPH_COUNT          38U

/* Performance grades describe maximum burst capability, not measured bandwidth. */
typedef uint32_t dma_mgr_performance_t;

#define DMA_MGR_PERF_ANY                   0U
#define DMA_MGR_PERF_16B                   16U
#define DMA_MGR_PERF_32B                   32U
#define DMA_MGR_PERF_64B                   64U
#define DMA_MGR_PERF_128B                  128U

#define DMA_MGR_FLAG_MANDATORY_INSTANCE    (1U << 0)
#define DMA_MGR_FLAG_OPTIONAL_INSTANCE     (1U << 1)
#define DMA_MGR_FLAG_MANDATORY_CHANNEL     (1U << 2)
#define DMA_MGR_FLAG_OPTIONAL_CHANNEL      (1U << 3)
#define DMA_MGR_FLAG_MANDATORY_PERFORMANCE (1U << 4)
#define DMA_MGR_FLAG_OPTIONAL_PERFORMANCE  (1U << 5)

#define DMA_MGR_EVENT_NONE                 0U
#define DMA_MGR_EVENT_TX                   1U
#define DMA_MGR_EVENT_RX                   2U
#define DMA_MGR_EVENT_RX_INJECT            3U
#define DMA_MGR_EVENT_TRIGGER              4U

typedef struct {
    uint16_t flags;                     /**< DMA_MGR_FLAG_* constraints and preferences. */
    uint8_t dma_id;                     /**< Used only with an INSTANCE flag. */
    uint8_t channel_id;                 /**< Used only with a CHANNEL flag. */
    uint8_t event;                      /**< DMA_MGR_EVENT_*; NONE for M2M. */
    dma_mgr_performance_t performance;  /**< Minimum grade when mandatory. */
    const struct bflb_device_s *periph; /**< Actual peripheral device; NULL for M2M. */
} dma_mgr_request_t;

typedef struct {
    uint32_t fifo_addr; /**< Zero for triggers with caller-selected addresses. */
    uint8_t request_id; /**< Hardware DMA request number. */
} dma_mgr_periph_info_t;

/* Masks use DMA_DATA_WIDTH_* / DMA_BURST_*; width * burst must fit max_burst_bytes. */
typedef struct {
    uint8_t width_mask;
    uint8_t burst_mask;
    uint16_t max_burst_bytes;
    dma_mgr_performance_t max_performance;
    uint64_t periph_mask; /**< Bit DMA_MGR_PERIPH_*; NONE is M2M. */
} dma_mgr_caps_t;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Exclusively allocate a DMA channel without starting a transfer.
 *
 * Task/boot context after board clock initialization. A zero request is M2M.
 * Channels stay allocated while stopped; each peripheral/event pair is exclusive.
 * MANDATORY flags constrain allocation; OPTIONAL flags allow fallback.
 * INSTANCE and CHANNEL select dma_id and channel_id independently; both mandatory
 * flags together select exactly one channel. Unflagged values are ignored.
 * Do not combine MANDATORY and OPTIONAL for the same attribute.
 * Optional preferences are ordered: instance, channel, then performance.
 * Without a performance preference, the lowest eligible grade is allocated first.
 * Performance grades describe burst capability, not guaranteed bandwidth.
 * Mandatory performance requires at least the requested grade.
 * Optional performance prefers the highest grade up to the requested grade,
 * then permits a fallback when all such channels are unavailable.
 * Query the bound request number and FIFO address with get_periph_info().
 * Reserve legacy channels in Kconfig. All BL618DG images must use the same
 * owner values (0: AP, 1: NP, 2: LP); only the selected core may allocate.
 *
 * @return 0 on success; -EINVAL for bad arguments/flags, -ENODEV for an
 * unavailable mandatory instance, -ENOTSUP for impossible constraints (including
 * a channel number absent from the selected instance),
 * -EACCES for resources outside this core's pool, -EBUSY for occupied
 * resources. On failure, *dma is NULL.
 */
int dma_mgr_request(const dma_mgr_request_t *request, struct bflb_device_s **dma);

/** Query a managed channel's bound peripheral without MMIO. -ENOTSUP for M2M;
 * -EINVAL for NULL arguments or an unallocated channel. */
int dma_mgr_get_periph_info(const struct bflb_device_s *dma, dma_mgr_periph_info_t *info);

/**
 * @brief Return a channel allocated by dma_mgr_request().
 *
 * Task/boot context. Stop peripheral requests and the channel, finish callbacks.
 * This checks Enable and Active independently of the legacy isbusy() API.
 * -EBUSY retains the allocation and route for
 * retry once idle. Success clears the user callback/transfer state and restores the route;
 * shared IRQs remain enabled. Do not use the device after successful release.
 *
 * @return 0; -EBUSY if enabled/active; -EINVAL if not an allocated device.
 */
int dma_mgr_release(struct bflb_device_s *dma);

/** Retry release outside critical sections for up to timeout_us; zero is
 * nonblocking. -ETIMEDOUT retains ownership; only clear the handle on success. */
int dma_mgr_release_timeout(struct bflb_device_s *dma, uint32_t timeout_us);

/** Query capabilities without MMIO; -EINVAL for NULL, -ENOTSUP for non-DMA. */
int dma_mgr_get_caps(const struct bflb_device_s *dma, dma_mgr_caps_t *caps);

#ifdef __cplusplus
}
#endif

#endif

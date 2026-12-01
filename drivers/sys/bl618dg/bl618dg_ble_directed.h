#ifndef BL618DG_BLE_DIRECTED_H
#define BL618DG_BLE_DIRECTED_H

#include <stdint.h>

#define BL_DIR_LEAD_US       30000U
#define BL_DIR_MAX_PERIOD_US 60000000U

static inline int bl_dir_config_valid(uint32_t period, uint32_t window)
{
    return window != 0U && window <= 1280000U && window % 625U == 0U &&
           period <= BL_DIR_MAX_PERIOD_US && period >= window + 2U * BL_DIR_LEAD_US;
}

/* Keep the original phase. The caller adds P first after a completed window. */
static inline uint32_t bl_dir_advance(uint64_t *next, uint64_t now, uint32_t period)
{
    uint64_t limit = now + BL_DIR_LEAD_US;
    if (*next > limit) return 0U;
    uint64_t count = (limit - *next) / period + 1U;
    *next += count * period;
    return count > UINT32_MAX ? UINT32_MAX : (uint32_t)count;
}

/* RTC absolute time -> corrected BLE half-slot/fine offset. At most 60 s ahead,
 * well inside the 28-bit BLE clock half range. ppm is RTC's measured error. */
static inline int bl_dir_target(uint64_t target, uint64_t rtc_now, uint32_t hs,
                                uint16_t hus, int32_t ppm, uint32_t *out_hs, uint16_t *out_hus)
{
    if (target <= rtc_now || target - rtc_now > BL_DIR_MAX_PERIOD_US ||
        hus > 624U || ppm <= -1000000 || ppm >= 1000000) return -1;
    uint64_t delta_hus = ((target - rtc_now) * 2000000U + (1000000 + ppm) / 2U) /
                         (1000000 + ppm) + hus;
    *out_hs = (hs + delta_hus / 625U) & 0x0fffffffU;
    *out_hus = delta_hus % 625U;
    return 0;
}
/* Legacy CONNECT_IND LLData, in on-air little-endian order. The same
 * parameter gate runs before the LPFW first event and before APP acceptance. */
static inline uint16_t bl_dir_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline int bl_dir_connect_valid(const uint8_t *ll)
{
    uint16_t offset = bl_dir_le16(ll + 8), interval = bl_dir_le16(ll + 10);
    uint16_t latency = bl_dir_le16(ll + 12), timeout = bl_dir_le16(ll + 14);
    unsigned channels = 0;
    for (unsigned i = 16; i < 21; i++)
        for (unsigned b = 0; b < 8; b++) channels += (ll[i] >> b) & 1U;
    if (!ll[7] || ll[7] > 16 || interval < 6 || interval > 3200 ||
        ll[7] >= interval || offset > interval || latency > 499 ||
        timeout < 10 || timeout > 3200 ||
        (uint32_t)timeout * 4U <= ((uint32_t)latency + 1U) * interval ||
        (ll[20] & 0xE0U) || channels < 2 ||
        (ll[21] & 31U) < 5 || (ll[21] & 31U) > 16) return 0;
    return 1;
}
#endif

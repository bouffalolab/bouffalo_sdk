/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef APP_SD_MONITOR_H
#define APP_SD_MONITOR_H

#include <stdbool.h>
#include <stdint.h>

#define SD_MONITOR_REMOVE_FAILURE_LIMIT 2U

enum sd_monitor_card_state {
    SD_MONITOR_CARD_ABSENT,
    SD_MONITOR_CARD_ATTACHING,
    SD_MONITOR_CARD_READY,
};

#define APP_SD_POLL_INTERVAL_MS CONFIG_MSC_READER_POLL_INTERVAL_MS

struct app_sd_monitor_status {
    enum sd_monitor_card_state card_state;
    uint8_t failure_count;
    bool sd_initialized;
    uint32_t sd_block_count;
    uint32_t sd_bus_clock_hz;
    uint8_t sd_bus_width;
};

int app_sd_monitor_init(void);
bool app_sd_monitor_get_status(struct app_sd_monitor_status *status);

#endif /* APP_SD_MONITOR_H */

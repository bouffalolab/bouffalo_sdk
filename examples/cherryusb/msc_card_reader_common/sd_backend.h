/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef SD_BACKEND_H
#define SD_BACKEND_H

#include <stdbool.h>
#include <stdint.h>

#include "app_media.h"
#include "sdh_sd.h"

#define SD_BACKEND_BLOCK_SIZE 512U

struct sd_backend {
    struct sdh_host_s host;
    struct sd_card_s card;
    uint32_t block_count;
    uint32_t block_size;
    uint32_t bus_clock_hz;
    uint8_t bus_width;
    bool write_protected;
    bool initialized;
    bool active;
};

int sd_backend_init(struct sd_backend *backend);
int sd_backend_probe(struct sd_backend *backend);
void sd_backend_deactivate(struct sd_backend *backend);
void sd_backend_deinit(struct sd_backend *backend);

bool sd_backend_is_initialized(const struct sd_backend *backend);
uint32_t sd_backend_block_count(const struct sd_backend *backend);
uint32_t sd_backend_block_size(const struct sd_backend *backend);
bool sd_backend_write_protected(const struct sd_backend *backend);
uint32_t sd_backend_bus_clock_hz(const struct sd_backend *backend);
uint8_t sd_backend_bus_width(const struct sd_backend *backend);

const struct card_reader_backend_ops *sd_backend_ops(void);

#endif /* SD_BACKEND_H */

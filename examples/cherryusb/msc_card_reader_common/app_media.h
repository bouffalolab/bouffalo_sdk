/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef APP_MEDIA_H
#define APP_MEDIA_H

#include <stdbool.h>
#include <stdint.h>

struct app_msc_media_info {
    bool present;
    bool ready;
    bool write_protected;
    uint32_t block_count;
    uint32_t block_size;
    uint32_t generation;
};

struct card_reader_backend_ops {
    int (*read)(void *context, uint32_t sector, uint8_t *buffer,
                uint32_t length);
    int (*write)(void *context, uint32_t sector, const uint8_t *buffer,
                 uint32_t length);
    int (*health_check)(void *context);
    void (*deactivate)(void *context);
};

int app_media_init(void);
int app_media_attach_backend(
    const struct card_reader_backend_ops *backend_ops, void *backend_context,
    uint32_t block_count, uint32_t block_size, bool write_protected);
int app_media_remove(void);
bool app_media_get_info(struct app_msc_media_info *info);
int app_media_read(uint32_t generation, uint32_t sector, uint8_t *buffer,
                   uint32_t length);
int app_media_write(uint32_t generation, uint32_t sector,
                    const uint8_t *buffer, uint32_t length);
int app_media_check_health(uint32_t generation);

#endif /* APP_MEDIA_H */

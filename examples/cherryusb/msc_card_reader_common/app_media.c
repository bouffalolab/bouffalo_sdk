/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "app_media.h"

#include <stddef.h>
#include <string.h>

#include "usb_osal.h"

struct card_reader_media {
    struct app_msc_media_info info;
    const struct card_reader_backend_ops *backend_ops;
    void *backend_context;
};

/* Private media operations. Public callers serialize access below. */
static bool card_reader_backend_valid(
    const struct card_reader_backend_ops *backend_ops, void *backend_context)
{
    return backend_ops != NULL && backend_context != NULL &&
           backend_ops->read != NULL && backend_ops->write != NULL &&
           backend_ops->health_check != NULL &&
           backend_ops->deactivate != NULL;
}

static void card_reader_media_init(struct card_reader_media *media)
{
    if (media != NULL) {
        memset(media, 0, sizeof(*media));
    }
}

static int card_reader_media_attach(struct card_reader_media *media,
                             const struct card_reader_backend_ops *backend_ops,
                             void *backend_context, uint32_t block_count,
                             uint32_t block_size, bool write_protected)
{
    uint32_t generation;

    if (media == NULL ||
        !card_reader_backend_valid(backend_ops, backend_context) ||
        block_count == 0 || block_size == 0) {
        return -1;
    }

    if (media->info.present &&
        (media->backend_ops != backend_ops ||
         media->backend_context != backend_context)) {
        media->backend_ops->deactivate(media->backend_context);
    }

    generation = media->info.generation + 1U;
    media->backend_ops = backend_ops;
    media->backend_context = backend_context;
    media->info.present = true;
    media->info.ready = true;
    media->info.write_protected = write_protected;
    media->info.block_count = block_count;
    media->info.block_size = block_size;
    media->info.generation = generation;
    return 0;
}

static bool card_reader_media_detach(struct card_reader_media *media)
{
    const struct card_reader_backend_ops *backend_ops;
    void *backend_context;

    if (media == NULL || !media->info.present) {
        return false;
    }

    backend_ops = media->backend_ops;
    backend_context = media->backend_context;
    media->info.present = false;
    media->info.ready = false;
    media->info.write_protected = false;
    media->info.block_count = 0;
    media->info.block_size = 0;
    media->info.generation++;
    media->backend_ops = NULL;
    media->backend_context = NULL;

    if (backend_ops != NULL && backend_ops->deactivate != NULL) {
        backend_ops->deactivate(backend_context);
    }
    return true;
}

static bool card_reader_media_snapshot(const struct card_reader_media *media,
                                struct app_msc_media_info *info)
{
    if (media == NULL || info == NULL) {
        return false;
    }

    *info = media->info;
    return true;
}

static int card_reader_media_validate_io(
    const struct card_reader_media *media, uint32_t sector,
    const void *buffer, uint32_t length, bool write)
{
    uint32_t transfer_blocks;

    if (media == NULL || buffer == NULL || !media->info.present ||
        !media->info.ready || media->backend_ops == NULL ||
        media->backend_context == NULL || media->info.block_size == 0 ||
        length == 0 || (length % media->info.block_size) != 0 ||
        (write && media->info.write_protected)) {
        return -1;
    }

    transfer_blocks = length / media->info.block_size;
    if (sector >= media->info.block_count ||
        transfer_blocks > (media->info.block_count - sector)) {
        return -1;
    }
    return 0;
}

static int card_reader_media_read(struct card_reader_media *media, uint32_t sector,
                           uint8_t *buffer, uint32_t length)
{
    if (card_reader_media_validate_io(media, sector, buffer, length,
                                      false) < 0) {
        return -1;
    }

    return media->backend_ops->read(media->backend_context, sector, buffer,
                                    length);
}

static int card_reader_media_write(struct card_reader_media *media, uint32_t sector,
                            const uint8_t *buffer, uint32_t length)
{
    if (card_reader_media_validate_io(media, sector, buffer, length,
                                      true) < 0) {
        return -1;
    }

    return media->backend_ops->write(media->backend_context, sector, buffer,
                                     length);
}

static int card_reader_media_health_check(struct card_reader_media *media)
{
    if (media == NULL || !media->info.present || !media->info.ready ||
        media->backend_ops == NULL || media->backend_context == NULL ||
        media->backend_ops->health_check == NULL) {
        return -1;
    }

    return media->backend_ops->health_check(media->backend_context);
}

static struct card_reader_media media;
static struct app_msc_media_info published_info;
static usb_osal_mutex_t media_mutex;
static bool media_initialized;

static void app_media_publish_locked(void)
{
    struct app_msc_media_info info;
    size_t critical_state;

    card_reader_media_snapshot(&media, &info);
    critical_state = usb_osal_enter_critical_section();
    published_info = info;
    usb_osal_leave_critical_section(critical_state);
}

int app_media_init(void)
{
    if (media_initialized) {
        return 0;
    }

    card_reader_media_init(&media);
    media_mutex = usb_osal_mutex_create();
    if (media_mutex == NULL) {
        return -1;
    }
    app_media_publish_locked();
    media_initialized = true;
    return 0;
}

int app_media_attach_backend(
    const struct card_reader_backend_ops *backend_ops, void *backend_context,
    uint32_t block_count, uint32_t block_size, bool write_protected)
{
    int ret;

    if (!media_initialized || media_mutex == NULL ||
        usb_osal_mutex_take(media_mutex) < 0) {
        return -1;
    }

    ret = card_reader_media_attach(&media, backend_ops, backend_context,
                                   block_count, block_size,
                                   write_protected);
    if (ret == 0) {
        app_media_publish_locked();
    }
    usb_osal_mutex_give(media_mutex);
    return ret;
}

int app_media_remove(void)
{
    bool removed;

    if (!media_initialized || media_mutex == NULL ||
        usb_osal_mutex_take(media_mutex) < 0) {
        return -1;
    }

    removed = card_reader_media_detach(&media);
    if (removed) {
        app_media_publish_locked();
    }
    usb_osal_mutex_give(media_mutex);
    return removed ? 1 : 0;
}

bool app_media_get_info(struct app_msc_media_info *info)
{
    size_t critical_state;

    if (!media_initialized || info == NULL) {
        return false;
    }

    critical_state = usb_osal_enter_critical_section();
    *info = published_info;
    usb_osal_leave_critical_section(critical_state);
    return true;
}

static bool app_media_generation_matches_locked(uint32_t generation)
{
    struct app_msc_media_info info;

    return card_reader_media_snapshot(&media, &info) && info.present &&
           info.ready && info.generation == generation;
}

int app_media_read(uint32_t generation, uint32_t sector, uint8_t *buffer,
                   uint32_t length)
{
    int ret;

    if (!media_initialized || media_mutex == NULL ||
        usb_osal_mutex_take(media_mutex) < 0) {
        return -1;
    }

    if (!app_media_generation_matches_locked(generation)) {
        ret = -1;
    } else {
        ret = card_reader_media_read(&media, sector, buffer, length);
    }
    usb_osal_mutex_give(media_mutex);
    return ret;
}

int app_media_write(uint32_t generation, uint32_t sector,
                    const uint8_t *buffer, uint32_t length)
{
    int ret;

    if (!media_initialized || media_mutex == NULL ||
        usb_osal_mutex_take(media_mutex) < 0) {
        return -1;
    }

    if (!app_media_generation_matches_locked(generation)) {
        ret = -1;
    } else {
        ret = card_reader_media_write(&media, sector, buffer, length);
    }
    usb_osal_mutex_give(media_mutex);
    return ret;
}

int app_media_check_health(uint32_t generation)
{
    int ret;

    if (!media_initialized || media_mutex == NULL ||
        usb_osal_mutex_take(media_mutex) < 0) {
        return -1;
    }

    if (!app_media_generation_matches_locked(generation)) {
        ret = -1;
    } else {
        ret = card_reader_media_health_check(&media);
    }
    usb_osal_mutex_give(media_mutex);
    return ret;
}

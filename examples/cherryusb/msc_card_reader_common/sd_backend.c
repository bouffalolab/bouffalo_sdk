/*
 * Copyright (c) 2026, Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "sd_backend.h"
#include "sdh_spec.h"
#include "bflb_irq.h"

#include <stddef.h>
#include <string.h>

static void sd_backend_release_host(struct sd_backend *backend)
{
    struct sdh_host_s *host = &backend->host;
    struct bflb_device_s *dev = host->sdh_dev;

    /* The stock SDH deinit frees OS objects without detaching its IRQ.
     * This application's repeated hotplug probes must quiesce the IRQ first,
     * including after an unsuccessful card initialization. */
    if (dev != NULL && dev->irq_num != 0xffU) {
        bflb_irq_disable(dev->irq_num);
        bflb_irq_detach(dev->irq_num);
        bflb_irq_clear_pending(dev->irq_num);
    }
    if (backend->card.host != NULL) {
        sdh_sd_deinit(&backend->card);
    }
    /* Deinit resets the SDH peripheral. Clear any level-triggered pending
     * CPU interrupt again after that reset, before a later probe enables it. */
    if (dev != NULL && dev->irq_num != 0xffU) {
        bflb_irq_clear_pending(dev->irq_num);
    }
}

static uint8_t sd_backend_decode_bus_width(uint8_t status_width)
{
    if (status_width == 0U) {
        return 1U;
    }
    if (status_width == 2U) {
        return 4U;
    }
    return 0U;
}

int sd_backend_init(struct sd_backend *backend)
{
    int ret;

    if (backend == NULL) {
        return -1;
    }

    memset(backend, 0, sizeof(*backend));
    ret = sdh_sd_card_init(&backend->card, &backend->host);
    if (ret < 0) {
        sd_backend_release_host(backend);
        memset(backend, 0, sizeof(*backend));
        return ret;
    }

    backend->initialized = true;
    if (backend->card.block_size != SD_BACKEND_BLOCK_SIZE ||
        backend->card.block_count == 0U) {
        sd_backend_deinit(backend);
        return -1;
    }

    backend->block_size = backend->card.block_size;
    backend->block_count = backend->card.block_count;
    backend->bus_clock_hz = backend->card.bus_clock_hz;
    backend->bus_width = sd_backend_decode_bus_width(
        backend->card.sd_status.dat_bus_width);
    backend->write_protected =
        backend->card.sd_csd.perm_write_protect != 0U ||
        backend->card.sd_csd.tmp_write_protect != 0U;
    backend->active = true;
    return 0;
}

int sd_backend_probe(struct sd_backend *backend)
{
    struct bflb_sdh_cmd_cfg_s cmd = { 0 };
    struct sdh_host_transfer_s transfer = { &cmd, NULL };
    int ret;

    if (backend == NULL || !backend->initialized || !backend->active) {
        return -1;
    }

    /* CMD13 media polling belongs to the application. Use the public host
     * transfer API rather than exporting a private SD protocol helper. */
    cmd.index = CMD_SEND_STATUS;
    cmd.cmd_type = SDH_CMD_TPYE_NORMAL;
    cmd.resp_type = SDH_RESP_TPYE_R1;
    cmd.argument = (uint32_t)backend->card.sd_rca << 16;
    ret = sdh_host_transfer(&backend->host, &transfer);
    if (ret == 0) {
        ret = sdh_host_wait_done(&backend->host, &transfer);
    }
    if (ret < 0) {
        return ret;
    }
    return R1_ERR_STATUS(cmd.resp[0]) ? -1 : 0;
}

void sd_backend_deactivate(struct sd_backend *backend)
{
    if (backend != NULL) {
        backend->active = false;
    }
}

void sd_backend_deinit(struct sd_backend *backend)
{
    if (backend == NULL || !backend->initialized) {
        return;
    }

    sd_backend_release_host(backend);
    memset(backend, 0, sizeof(*backend));
}

static int sd_backend_validate_io(const struct sd_backend *backend,
                                  uint32_t sector, const void *buffer,
                                  uint32_t length)
{
    uint32_t transfer_blocks;

    if (backend == NULL || !backend->initialized || !backend->active ||
        buffer == NULL || length == 0U ||
        (length % SD_BACKEND_BLOCK_SIZE) != 0U) {
        return -1;
    }

    transfer_blocks = length / SD_BACKEND_BLOCK_SIZE;
    if (sector >= backend->block_count ||
        transfer_blocks > (backend->block_count - sector)) {
        return -1;
    }
    return 0;
}

static int sd_backend_read(void *context, uint32_t sector, uint8_t *buffer,
                           uint32_t length)
{
    struct sd_backend *backend = context;

    if (sd_backend_validate_io(backend, sector, buffer, length) < 0) {
        return -1;
    }
    return sdh_sd_read_blocks(&backend->card, buffer, sector,
                              length / SD_BACKEND_BLOCK_SIZE);
}

static int sd_backend_write(void *context, uint32_t sector,
                            const uint8_t *buffer, uint32_t length)
{
    struct sd_backend *backend = context;

    if (sd_backend_validate_io(backend, sector, buffer, length) < 0) {
        return -1;
    }
    return sdh_sd_write_blocks(&backend->card, (void *)buffer, sector,
                               length / SD_BACKEND_BLOCK_SIZE);
}

static int sd_backend_health_check(void *context)
{
    return sd_backend_probe(context);
}

static void sd_backend_deactivate_callback(void *context)
{
    sd_backend_deactivate(context);
}

bool sd_backend_is_initialized(const struct sd_backend *backend)
{
    return backend != NULL && backend->initialized;
}

uint32_t sd_backend_block_count(const struct sd_backend *backend)
{
    return backend != NULL ? backend->block_count : 0U;
}

uint32_t sd_backend_block_size(const struct sd_backend *backend)
{
    return backend != NULL ? backend->block_size : 0U;
}

bool sd_backend_write_protected(const struct sd_backend *backend)
{
    return backend != NULL && backend->write_protected;
}

uint32_t sd_backend_bus_clock_hz(const struct sd_backend *backend)
{
    return backend != NULL ? backend->bus_clock_hz : 0U;
}

uint8_t sd_backend_bus_width(const struct sd_backend *backend)
{
    return backend != NULL ? backend->bus_width : 0U;
}

const struct card_reader_backend_ops *sd_backend_ops(void)
{
    static const struct card_reader_backend_ops ops = {
        .read = sd_backend_read,
        .write = sd_backend_write,
        .health_check = sd_backend_health_check,
        .deactivate = sd_backend_deactivate_callback,
    };

    return &ops;
}

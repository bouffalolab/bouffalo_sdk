/**
 * @file lfs_sdh_sdcard.c
 * @brief LittleFS block device port on top of the SD host (TF card).
 *
 * Copyright (c) 2021 Bouffalolab team
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 */

#include <errno.h>
#include <string.h>

#include "lfs.h"
#include "lfs_sdh_port.h"

#include "board.h"

#define DBG_TAG "LFS_SDH"
#include "log.h"

#define LFS_SDH_SECTOR_SIZE SD_DEFAULT_BLOCK_SIZE

#if defined(LFS_THREADSAFE) && defined(CONFIG_FREERTOS)
static int lfs_sdh_giant_lock(const struct lfs_config *c)
{
    struct lfs_sdh_context *ctx = c->context;

#if configUSE_RECURSIVE_MUTEXES
    xSemaphoreTakeRecursive(ctx->fs_giant_lock, portMAX_DELAY);
#else
    xSemaphoreTake(ctx->fs_giant_lock, portMAX_DELAY);
#endif
    return 0;
}

static int lfs_sdh_giant_unlock(const struct lfs_config *c)
{
    struct lfs_sdh_context *ctx = c->context;

#if configUSE_RECURSIVE_MUTEXES
    xSemaphoreGiveRecursive(ctx->fs_giant_lock);
#else
    xSemaphoreGive(ctx->fs_giant_lock);
#endif
    return 0;
}
#endif

/*****************************************************************************
 * @brief        Read a region in a block. Negative error codes are propagated
 *               to the user.
 *****************************************************************************/
static int lfs_sdh_read(const struct lfs_config *c, lfs_block_t block, lfs_off_t off, void *buffer, lfs_size_t size)
{
    struct lfs_sdh_context *ctx = c->context;
    uint32_t sectors;
    uint32_t lba;

    if ((size == 0) || (off % LFS_SDH_SECTOR_SIZE) || (size % LFS_SDH_SECTOR_SIZE)) {
        LOG_E("unaligned read, off %u size %u\r\n", (uint32_t)off, (uint32_t)size);
        return LFS_ERR_INVAL;
    }

    sectors = size / LFS_SDH_SECTOR_SIZE;
    lba = block * ctx->sectors_per_block + off / LFS_SDH_SECTOR_SIZE;

    if (sdh_sd_read_blocks(&ctx->sd_card, buffer, lba, sectors) < 0) {
        LOG_E("read failed, lba %u sectors %u\r\n", lba, sectors);
        return LFS_ERR_IO;
    }

    return 0;
}

/*****************************************************************************
 * @brief        Program a region in a block. The block must have previously
 *               been erased. Negative error codes are propagated to the user.
 *****************************************************************************/
static int lfs_sdh_prog(const struct lfs_config *c, lfs_block_t block, lfs_off_t off, const void *buffer,
                        lfs_size_t size)
{
    struct lfs_sdh_context *ctx = c->context;
    uint32_t sectors;
    uint32_t lba;

    if ((size == 0) || (off % LFS_SDH_SECTOR_SIZE) || (size % LFS_SDH_SECTOR_SIZE)) {
        LOG_E("unaligned prog, off %u size %u\r\n", (uint32_t)off, (uint32_t)size);
        return LFS_ERR_INVAL;
    }

    sectors = size / LFS_SDH_SECTOR_SIZE;
    lba = block * ctx->sectors_per_block + off / LFS_SDH_SECTOR_SIZE;

    if (sdh_sd_write_blocks(&ctx->sd_card, (void *)buffer, lba, sectors) < 0) {
        LOG_E("write failed, lba %u sectors %u\r\n", lba, sectors);
        return LFS_ERR_IO;
    }

    return 0;
}

/*****************************************************************************
 * @brief        Erase a block.
 *
 * The SD card manages erase inside its own flash translation layer, so a
 * CMD32/33/38 erase for every LittleFS block only adds latency and wear.
 * Overwriting an already programmed sector is valid on an SD card.
 *****************************************************************************/
static int lfs_sdh_erase(const struct lfs_config *c, lfs_block_t block)
{
    (void)c;
    (void)block;
    return 0;
}

/*****************************************************************************
 * @brief        Sync the state of the underlying block device.
 *
 * sdh_sd_write_blocks() already waits for the data transfer to complete, so
 * there is nothing left to flush here.
 *****************************************************************************/
static int lfs_sdh_sync(const struct lfs_config *c)
{
    (void)c;
    return 0;
}

static int lfs_sdh_setup(struct lfs_sdh_context *ctx, struct lfs_config *cfg)
{
    if ((cfg->read_size == 0) || (cfg->prog_size == 0) || (cfg->block_size == 0) ||
        (cfg->read_size % LFS_SDH_SECTOR_SIZE) || (cfg->prog_size % LFS_SDH_SECTOR_SIZE) ||
        (cfg->block_size % cfg->prog_size)) {
        LOG_E("invalid geometry, read %u prog %u block %u\r\n", (uint32_t)cfg->read_size, (uint32_t)cfg->prog_size,
              (uint32_t)cfg->block_size);
        errno = EINVAL;
        return -1;
    }

    if (!ctx->inited) {
        board_sdh_gpio_init();

        if (sdh_sd_card_init(&ctx->sd_card, &ctx->sdh_host) < 0) {
            LOG_E("SD card init failed\r\n");
            errno = ENODEV;
            return -1;
        }
        ctx->inited = true;
    }

    ctx->sectors_per_block = cfg->block_size / LFS_SDH_SECTOR_SIZE;

    cfg->context = ctx;
    cfg->read = lfs_sdh_read;
    cfg->prog = lfs_sdh_prog;
    cfg->erase = lfs_sdh_erase;
    cfg->sync = lfs_sdh_sync;
    cfg->block_count = ctx->sd_card.block_count / ctx->sectors_per_block;

#if defined(LFS_THREADSAFE) && defined(CONFIG_FREERTOS)
    cfg->lock = lfs_sdh_giant_lock;
    cfg->unlock = lfs_sdh_giant_unlock;

    if (ctx->fs_giant_lock == NULL) {
#if configUSE_RECURSIVE_MUTEXES
        ctx->fs_giant_lock = xSemaphoreCreateRecursiveMutex();
#else
        ctx->fs_giant_lock = xSemaphoreCreateMutex();
#endif
        if (ctx->fs_giant_lock == NULL) {
            errno = ENOMEM;
            return -1;
        }
    }
#endif

    LOG_I("SD card %u MiB, LittleFS block %u B, %u blocks\r\n",
          (uint32_t)(((uint64_t)ctx->sd_card.block_count * LFS_SDH_SECTOR_SIZE) >> 20), (uint32_t)cfg->block_size,
          (uint32_t)cfg->block_count);

    return 0;
}

lfs_t *lfs_sdh_init(struct lfs_sdh_context *ctx, struct lfs_config *cfg)
{
    int ret;

    if (lfs_sdh_setup(ctx, cfg) < 0) {
        return NULL;
    }

    ret = lfs_mount(&ctx->lfs, cfg);
    if (ret) {
        /* Never format behind the application's back: a transient mount
         * failure would otherwise erase user data. */
        LOG_E("mount failed (%d), card not formatted or a different block size\r\n", ret);
        LOG_E("run 'mkfs' to format it explicitly, all data will be lost\r\n");
        errno = EIO;
        return NULL;
    }

    LOG_I("mount success\r\n");

    return &ctx->lfs;
}

int lfs_sdh_format(struct lfs_sdh_context *ctx, struct lfs_config *cfg)
{
    int ret;

    if (lfs_sdh_setup(ctx, cfg) < 0) {
        return -1;
    }

    LOG_W("formatting the card, all data will be lost\r\n");

    ret = lfs_format(&ctx->lfs, cfg);
    if (ret) {
        LOG_E("format failed (%d)\r\n", ret);
        return ret;
    }

    ret = lfs_mount(&ctx->lfs, cfg);
    if (ret) {
        LOG_E("mount after format failed (%d)\r\n", ret);
        return ret;
    }

    return 0;
}

int lfs_sdh_deinit(struct lfs_sdh_context *ctx)
{
    if (!ctx->inited) {
        return 0;
    }

#ifdef CONFIG_FREERTOS
    if (ctx->fs_giant_lock) {
        vSemaphoreDelete(ctx->fs_giant_lock);
        ctx->fs_giant_lock = NULL;
    }
#endif

    sdh_sd_deinit(&ctx->sd_card);
    ctx->inited = false;

    return 0;
}

/*
 * Copyright (c) 2026 Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "dhara_chry_nandflash_blockdev.h"

#include <stdint.h>

static bool blockdev_span_valid(const void *buffer, size_t size)
{
    return buffer != NULL && size <= UINTPTR_MAX - (uintptr_t)buffer;
}

static bool blockdev_overlap(const void *a, size_t a_size, const void *b, size_t b_size)
{
    return (uintptr_t)a < (uintptr_t)b + b_size && (uintptr_t)b < (uintptr_t)a + a_size;
}

static void blockdev_lock(dhara_chry_nandflash_blockdev_t *dev)
{
    if (dev->lock != NULL) {
        dev->lock(dev->lock_context);
    }
}

static void blockdev_unlock(dhara_chry_nandflash_blockdev_t *dev)
{
    if (dev->unlock != NULL) {
        dev->unlock(dev->lock_context);
    }
}

static int blockdev_result(dhara_chry_nandflash_blockdev_t *dev, int ret, dhara_error_t error)
{
    /* Some NAND callbacks cannot return an error. Their sticky result takes
     * precedence even if Dhara appears to have completed an operation. */
    if (dev->port.io_error != 0) {
        return dev->port.io_error;
    }
    if (ret == 0) {
        return 0;
    }
    switch (error) {
        case DHARA_E_ECC:
            return -CHRY_SPI_ERR_ECC;
        case DHARA_E_BAD_BLOCK:
        case DHARA_E_TOO_BAD:
            return DHARA_CHRY_NANDFLASH_ERR_BAD_BLOCK;
        case DHARA_E_JOURNAL_FULL:
        case DHARA_E_MAP_FULL:
            return DHARA_CHRY_NANDFLASH_ERR_FULL;
        case DHARA_E_IO:
            return -CHRY_SPI_ERR_IO;
        default:
            return DHARA_CHRY_NANDFLASH_ERR_RECOVERY;
    }
}

static int blockdev_check_blank(dhara_chry_nandflash_blockdev_t *dev, uint32_t reserved_bad_blocks)
{
    const nand_chip_param_t *chip = dev->port.nandflash->chip;
    const uint32_t length = chip->page_size + chip->spare_size;
    uint32_t good_blocks = 0;
    int ret;

    for (uint32_t block = 0; block < dev->port.nand.num_blocks; block++) {
        if (dhara_nand_is_bad(&dev->port.nand, block)) {
            if (dev->port.io_error != 0) {
                return dev->port.io_error;
            }
            continue;
        }
        good_blocks++;
        for (uint32_t page = 0; page < chip->pages_per_block; page++) {
            ret = chry_nandflash_read(dev->port.nandflash, dev->port.start_block + block,
                                      page, 0, dev->port.page_buffer, length);
            if (ret != 0) {
                return ret;
            }
            for (uint32_t byte = 0; byte < length; byte++) {
                if (dev->port.page_buffer[byte] != 0xffU) {
                    return DHARA_CHRY_NANDFLASH_ERR_RECOVERY;
                }
            }
        }
    }
    return dev->port.nand.num_blocks - good_blocks <= reserved_bad_blocks ?
               0 :
               DHARA_CHRY_NANDFLASH_ERR_FULL;
}

int dhara_chry_nandflash_blockdev_open(dhara_chry_nandflash_blockdev_t *dev,
                                       const dhara_chry_nandflash_blockdev_config_t *config)
{
    dhara_chry_nandflash_blockdev_config_t cfg;
    const nand_chip_param_t *chip;
    struct dhara_map capacity_map;
    dhara_error_t error = DHARA_E_NONE;
    int ret;

    if (dev == NULL || config == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (dev->opened) {
        return DHARA_CHRY_NANDFLASH_ERR_STATE;
    }
    cfg = *config;
    if (cfg.nandflash == NULL || cfg.nandflash->chip == NULL || cfg.gc_ratio == 0 ||
        (cfg.lock == NULL) != (cfg.unlock == NULL)) {
        return -CHRY_SPI_ERR_INVAL;
    }
    chip = cfg.nandflash->chip;
    if (cfg.reserved_bad_blocks == 0) {
        cfg.reserved_bad_blocks = cfg.block_count / 20U + (cfg.block_count % 20U != 0);
        if (cfg.reserved_bad_blocks < DHARA_MAX_RETRIES) {
            cfg.reserved_bad_blocks = DHARA_MAX_RETRIES;
        }
    }
    if (cfg.block_count < 2U || cfg.reserved_bad_blocks >= cfg.block_count - 1U) {
        return -CHRY_SPI_ERR_RANGE;
    }
    /* The physical driver uses a 16-bit column and a 24-bit row address.
     * Validate before passing geometry into Dhara's shift-based helpers. */
    if (chip->page_size < 512U || chip->page_size > 32768U ||
        (chip->page_size & (chip->page_size - 1U)) || chip->pages_per_block < 2U ||
        (chip->pages_per_block & (chip->pages_per_block - 1U))) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (chip->page_size + chip->spare_size > 65536U ||
        cfg.page_buffer_size < chip->page_size + chip->spare_size ||
        cfg.map_buffer_size < chip->page_size ||
        chip->block_count > 0x1000000U / chip->pages_per_block) {
        return -CHRY_SPI_ERR_RANGE;
    }
    if (!blockdev_span_valid(cfg.page_buffer, cfg.page_buffer_size) ||
        !blockdev_span_valid(cfg.map_buffer, cfg.map_buffer_size) ||
        blockdev_overlap(cfg.page_buffer, cfg.page_buffer_size, cfg.map_buffer, cfg.map_buffer_size) ||
        blockdev_overlap(cfg.page_buffer, cfg.page_buffer_size, dev, sizeof(*dev)) ||
        blockdev_overlap(cfg.map_buffer, cfg.map_buffer_size, dev, sizeof(*dev))) {
        return -CHRY_SPI_ERR_INVAL;
    }

    memset(dev, 0, sizeof(*dev));
    ret = dhara_chry_nandflash_init(&dev->port, cfg.nandflash, cfg.start_block,
                                    cfg.block_count, cfg.page_buffer, cfg.page_buffer_size);
    if (ret != 0) {
        memset(dev, 0, sizeof(*dev));
        return ret;
    }
    dev->lock = cfg.lock;
    dev->unlock = cfg.unlock;
    dev->lock_context = cfg.lock_context;
    dev->page_buffer_size = cfg.page_buffer_size;
    dev->map_buffer_size = cfg.map_buffer_size;
    dhara_map_init(&dev->map, &dev->port.nand, cfg.map_buffer, cfg.gc_ratio);
    capacity_map = dev->map;
    capacity_map.journal.bb_last = cfg.reserved_bad_blocks;
    capacity_map.journal.bb_current = 0;
    dev->sector_count = dhara_map_capacity(&capacity_map);
    if (dev->sector_count == 0) {
        memset(dev, 0, sizeof(*dev));
        return -CHRY_SPI_ERR_RANGE;
    }

    blockdev_lock(dev);
    ret = dhara_map_resume(&dev->map, &error);
    if (dev->port.io_error != 0) {
        ret = dev->port.io_error;
    } else if (ret != 0 && error == DHARA_E_TOO_BAD) {
        /* A missing checkpoint is expected on blank NAND, but can also mean
         * corrupt media. Never erase or silently replace the latter. */
        ret = blockdev_check_blank(dev, cfg.reserved_bad_blocks);
    } else {
        ret = blockdev_result(dev, ret, error);
    }
    if (ret == 0) {
        const struct dhara_journal *journal = &dev->map.journal;
        const uint32_t pages = dev->port.nand.num_blocks << dev->port.nand.log2_ppb;

        if (journal->bb_last >= dev->port.nand.num_blocks ||
            journal->bb_current >= dev->port.nand.num_blocks ||
            journal->head >= pages || journal->tail >= pages ||
            (journal->root != DHARA_PAGE_NONE && journal->root >= pages)) {
            ret = DHARA_CHRY_NANDFLASH_ERR_RECOVERY;
        } else if (dhara_map_capacity(&dev->map) < dev->sector_count ||
                   dhara_map_size(&dev->map) > dev->sector_count) {
            ret = DHARA_CHRY_NANDFLASH_ERR_FULL;
        }
    }
    if (ret == 0) {
        dev->opened = true;
    }
    blockdev_unlock(dev);
    if (ret != 0) {
        memset(dev, 0, sizeof(*dev));
    }
    return ret;
}

static int blockdev_validate_buffer(dhara_chry_nandflash_blockdev_t *dev,
                                    const void *buffer, size_t size)
{
    if (!blockdev_span_valid(buffer, size) ||
        blockdev_overlap(buffer, size, dev, sizeof(*dev)) ||
        blockdev_overlap(buffer, size, dev->port.page_buffer, dev->page_buffer_size) ||
        blockdev_overlap(buffer, size, dev->map.journal.page_buf, dev->map_buffer_size)) {
        return -CHRY_SPI_ERR_INVAL;
    }
    return 0;
}

int dhara_chry_nandflash_blockdev_get_info(dhara_chry_nandflash_blockdev_t *dev,
                                           dhara_chry_nandflash_blockdev_info_t *info)
{
    int ret;

    if (dev == NULL || !dev->opened) {
        return DHARA_CHRY_NANDFLASH_ERR_STATE;
    }
    ret = blockdev_validate_buffer(dev, info, sizeof(*info));
    if (ret != 0) {
        return ret;
    }
    blockdev_lock(dev);
    info->sector_size = dev->port.nandflash->chip->page_size;
    info->sector_count = dev->sector_count;
    info->erase_block_sectors = dev->port.nandflash->chip->pages_per_block;
    blockdev_unlock(dev);
    return 0;
}

static int blockdev_transfer(dhara_chry_nandflash_blockdev_t *dev, uint32_t sector,
                             uint32_t count, void *data, bool write)
{
    dhara_error_t error = DHARA_E_NONE;
    uint32_t capacity;
    uint32_t size;
    int ret;

    if (dev == NULL || !dev->opened) {
        return DHARA_CHRY_NANDFLASH_ERR_STATE;
    }
    size = dev->port.nandflash->chip->page_size;
    capacity = dev->sector_count;
    if (!count || sector >= capacity || count > capacity - sector || count > SIZE_MAX / size) {
        return -CHRY_SPI_ERR_RANGE;
    }
    ret = blockdev_validate_buffer(dev, data, (size_t)count * size);
    if (ret != 0) {
        return ret;
    }

    blockdev_lock(dev);
    ret = blockdev_result(dev, 0, DHARA_E_NONE);
    for (uint32_t i = 0; ret == 0 && i < count; i++) {
        uint8_t *page = (uint8_t *)data + (size_t)i * size;
        int result;

        if (write && dhara_map_capacity(&dev->map) < capacity) {
            ret = DHARA_CHRY_NANDFLASH_ERR_FULL;
            break;
        }
        result = write ? dhara_map_write(&dev->map, sector + i, page, &error) :
                         dhara_map_read(&dev->map, sector + i, page, &error);
        ret = blockdev_result(dev, result, error);
        if (ret == 0 && write && dhara_map_capacity(&dev->map) < capacity) {
            ret = DHARA_CHRY_NANDFLASH_ERR_FULL;
        }
    }
    blockdev_unlock(dev);
    return ret;
}

int dhara_chry_nandflash_blockdev_read(dhara_chry_nandflash_blockdev_t *dev,
                                       uint32_t sector, uint32_t count, uint8_t *data)
{
    return blockdev_transfer(dev, sector, count, data, false);
}

int dhara_chry_nandflash_blockdev_write(dhara_chry_nandflash_blockdev_t *dev,
                                        uint32_t sector, uint32_t count, const uint8_t *data)
{
    return blockdev_transfer(dev, sector, count, (void *)data, true);
}

int dhara_chry_nandflash_blockdev_sync(dhara_chry_nandflash_blockdev_t *dev)
{
    dhara_error_t error = DHARA_E_NONE;
    int ret;

    if (dev == NULL || !dev->opened) {
        return DHARA_CHRY_NANDFLASH_ERR_STATE;
    }
    blockdev_lock(dev);
    ret = blockdev_result(dev, 0, DHARA_E_NONE);
    if (ret == 0) {
        ret = dhara_map_sync(&dev->map, &error);
        ret = blockdev_result(dev, ret, error);
        if (ret == 0 && dhara_map_capacity(&dev->map) < dev->sector_count) {
            ret = DHARA_CHRY_NANDFLASH_ERR_FULL;
        }
    }
    blockdev_unlock(dev);
    return ret;
}

int dhara_chry_nandflash_blockdev_close(dhara_chry_nandflash_blockdev_t *dev)
{
    int ret = dhara_chry_nandflash_blockdev_sync(dev);

    if (ret == 0) {
        dev->opened = false;
    }
    return ret;
}

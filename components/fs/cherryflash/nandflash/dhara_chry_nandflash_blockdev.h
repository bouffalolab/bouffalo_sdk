/*
 * Copyright (c) 2026 Bouffalo Lab
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef DHARA_CHRY_NANDFLASH_BLOCKDEV_H
#define DHARA_CHRY_NANDFLASH_BLOCKDEV_H

#include "dhara_chry_nandflash.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Transport/ECC errors retain their negative CHRY_SPI_ERR_* value. */
enum {
    DHARA_CHRY_NANDFLASH_ERR_STATE = -100,
    DHARA_CHRY_NANDFLASH_ERR_FULL = -101,
    DHARA_CHRY_NANDFLASH_ERR_RECOVERY = -102,
    DHARA_CHRY_NANDFLASH_ERR_BAD_BLOCK = -103
};

typedef struct {
    chry_nandflash_t *nandflash;
    uint32_t start_block;
    uint32_t block_count;
    uint8_t gc_ratio;
    uint32_t reserved_bad_blocks;
    uint8_t *page_buffer;
    uint32_t page_buffer_size;
    uint8_t *map_buffer;
    uint32_t map_buffer_size;
    void (*lock)(void *context);
    void (*unlock)(void *context);
    void *lock_context;
} dhara_chry_nandflash_blockdev_config_t;

typedef struct {
    uint32_t sector_size;
    uint32_t sector_count;
    uint32_t erase_block_sectors;
} dhara_chry_nandflash_blockdev_info_t;

typedef struct {
    dhara_chry_nandflash_t port;
    struct dhara_map map;
    void (*lock)(void *context);
    void (*unlock)(void *context);
    void *lock_context;
    uint32_t page_buffer_size;
    uint32_t map_buffer_size;
    uint32_t sector_count;
    bool opened;
} dhara_chry_nandflash_blockdev_t;

/* Zero-initialize dev before its first open. Initialize the physical NAND first.
 * One logical sector is one NAND main page; no 512-byte conversion is performed.
 * Keep partition bounds and a nonzero gc_ratio unchanged when reopening media.
 * reserved_bad_blocks is a fixed capacity policy: zero reserves the greater of
 * DHARA_MAX_RETRIES and 5% of partition blocks (rounded up). Keep it unchanged
 * when reopening. Exhausting this budget reports FULL; it never shrinks sectors.
 *
 * Both buffers and all device/host contexts remain caller-owned for the open
 * lifetime. page_buffer holds main+spare bytes and meets the transport's DMA/cache
 * requirements; map_buffer holds at least one main page. Buffers may not overlap
 * one another or dev. Read/write buffers may not overlap these workspaces.
 *
 * lock/unlock are an optional matched pair for complete block operations. They
 * must be distinct from a nonrecursive SPI transaction lock. Without them, the
 * caller serializes every operation. Lifecycle calls require exclusive access.
 * Open only accepts a missing checkpoint after confirming the partition is blank;
 * it never formats or erases the medium. Transport faults require physical NAND
 * recovery and reopening/resuming; pending unsynchronized data is not durable.
 */
int dhara_chry_nandflash_blockdev_open(dhara_chry_nandflash_blockdev_t *dev,
                                       const dhara_chry_nandflash_blockdev_config_t *config);

/* Sync before closing. A failed sync leaves the device open for diagnosis. */
int dhara_chry_nandflash_blockdev_close(dhara_chry_nandflash_blockdev_t *dev);
int dhara_chry_nandflash_blockdev_get_info(dhara_chry_nandflash_blockdev_t *dev,
                                           dhara_chry_nandflash_blockdev_info_t *info);
int dhara_chry_nandflash_blockdev_read(dhara_chry_nandflash_blockdev_t *dev,
                                       uint32_t sector, uint32_t count, uint8_t *data);
int dhara_chry_nandflash_blockdev_write(dhara_chry_nandflash_blockdev_t *dev,
                                        uint32_t sector, uint32_t count, const uint8_t *data);
int dhara_chry_nandflash_blockdev_sync(dhara_chry_nandflash_blockdev_t *dev);

#ifdef __cplusplus
}
#endif

#endif

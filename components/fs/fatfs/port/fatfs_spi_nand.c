/* Copyright (c) 2026 Bouffalo Lab
 * SPDX-License-Identifier: Apache-2.0
 * SDK diskio callbacks for a native-sector NAND block device.
 */
#include <stdio.h>
#include "board.h"
#include "chry_spi_port_bflb.h"
#include "dhara_chry_nandflash_blockdev.h"
#include "diskio.h"
#include "fatfs_spi_nand.h"

static chry_spi_bflb_port_t port;
static struct chry_spi_host host;
static chry_nandflash_t nand;
static dhara_chry_nandflash_blockdev_t flash;
static uint8_t page_buffer[4096U + 512U] __attribute__((aligned(64)));
static uint8_t map_buffer[4096U] __attribute__((aligned(64)));
static bool registered;

static int flash_status(void)
{
    return registered && flash.opened && !flash.port.io_error ? 0 : STA_NOINIT;
}

static int flash_close(void)
{
    if (flash.opened) {
        int result = dhara_chry_nandflash_blockdev_close(&flash);

        if (result) {
            return result;
        }
    }
    return port.initialized ? chry_spi_deinit(&host) : 0;
}

static int flash_initialize(void)
{
    int result;

    if (!registered) {
        return STA_NOINIT;
    }
    if (flash.opened) {
        /* Do not reset a live map or conceal a sticky transport fault. */
        return flash_status();
    }
    if (port.initialized) {
        /* A previous close failed; unregister must finish before retrying. */
        return STA_NOINIT;
    }

    port.spi = bflb_device_get_by_name("spi0");
    port.gpio = bflb_device_get_by_name("gpio");
    if (!port.spi || !port.gpio) {
        result = -CHRY_SPI_ERR_INVAL;
        goto fail;
    }
    port.frequency = 8000000U;
    host.iomode = CHRY_SPI_IOMODE_SINGLE;
    host.format = CHRY_SPI_FORMAT_MODE0;
    host.user_data = &port;
    result = chry_spi_init(&host);
    if (result) {
        goto fail;
    }
    result = chry_nandflash_init(&nand, &host, CONFIG_CHERRYFLASH_SPI_CS_PIN, port.frequency);
    if (result) {
        goto fail;
    }
    uint32_t sector_size = nand.chip->page_size;

    if ((sector_size != 512 && sector_size != 1024 && sector_size != 2048 && sector_size != 4096) ||
        sector_size < FF_MIN_SS || sector_size > FF_MAX_SS) {
        result = -CHRY_SPI_ERR_RANGE;
        goto fail;
    }
    dhara_chry_nandflash_blockdev_config_t config = {
        .nandflash = &nand,
        .block_count = nand.chip->block_count,
        .gc_ratio = 4,
        .page_buffer = page_buffer,
        .page_buffer_size = sizeof(page_buffer),
        .map_buffer = map_buffer,
        .map_buffer_size = sizeof(map_buffer),
    };

    result = dhara_chry_nandflash_blockdev_open(&flash, &config);
    if (!result) {
        return 0;
    }

fail:
    printf("FatFs NAND initialization failed: %d\r\n", result);
    int close_result = flash_close();

    if (close_result) {
        printf("FatFs NAND cleanup failed: %d\r\n", close_result);
    }
    return STA_NOINIT;
}

static int flash_access(BYTE *read_data, const BYTE *write_data, LBA_t start, UINT count)
{
    if (flash_status()) {
        return RES_NOTRDY;
    }
    if ((!read_data && !write_data) || !count || start > UINT32_MAX) {
        return RES_PARERR;
    }

    int result = write_data ? dhara_chry_nandflash_blockdev_write(&flash, (uint32_t)start, count, write_data) :
                              dhara_chry_nandflash_blockdev_read(&flash, (uint32_t)start, count, read_data);

    switch (result) {
        case 0:
            return RES_OK;

        case -CHRY_SPI_ERR_INVAL:
        case -CHRY_SPI_ERR_RANGE:
            return RES_PARERR;

        case DHARA_CHRY_NANDFLASH_ERR_STATE:
            return RES_NOTRDY;

        default:
            return RES_ERROR;
    }
}

static int flash_read(BYTE *data, LBA_t start, UINT count)
{
    return flash_access(data, NULL, start, count);
}

#if FF_FS_READONLY == 0
static int flash_write(const BYTE *data, LBA_t start, UINT count)
{
    if (!data) {
        return RES_PARERR;
    }

    return flash_access(NULL, data, start, count);
}
#endif

static int flash_control(BYTE request, void *output)
{
    if (flash_status()) {
        return RES_NOTRDY;
    }
    if (request == CTRL_SYNC) {
        return dhara_chry_nandflash_blockdev_sync(&flash) ? RES_ERROR : RES_OK;
    }
    if (!output) {
        return RES_PARERR;
    }

    dhara_chry_nandflash_blockdev_info_t info;

    if (dhara_chry_nandflash_blockdev_get_info(&flash, &info)) {
        return RES_ERROR;
    }

    switch (request) {
        case GET_BLOCK_SIZE:
            *(DWORD *)output = info.erase_block_sectors;
            return RES_OK;

        case GET_SECTOR_SIZE:
            *(WORD *)output = (WORD)info.sector_size;
            return RES_OK;

        case GET_SECTOR_COUNT:
            *(LBA_t *)output = info.sector_count;
            return RES_OK;

        default:
            return RES_PARERR;
    }
}

int fatfs_spi_nand_driver_register(void)
{
    if (pDiskioDriver[DEV_FLASH].disk_read && pDiskioDriver[DEV_FLASH].disk_read != flash_read) {
        return DHARA_CHRY_NANDFLASH_ERR_STATE;
    }
    if (registered) {
        return 0;
    }

    FATFS_DiskioDriverTypeDef callbacks = {
        .disk_status = flash_status,
        .disk_initialize = flash_initialize,
        .disk_read = flash_read,
#if FF_FS_READONLY == 0
        .disk_write = flash_write,
#endif
        .disk_ioctl = flash_control,
    };

    disk_driver_callback_init(DEV_FLASH, &callbacks);
    registered = true;
    return 0;
}

int fatfs_spi_nand_driver_unregister(void)
{
    if (!registered) {
        return 0;
    }

    int result = flash_close();

    if (!result) {
        /* Keep callbacks so an unregistered drive still reports not ready. */
        registered = false;
    }
    return result;
}

bool fatfs_spi_nand_is_empty(void)
{
    return !flash_status() && dhara_map_size(&flash.map) == 0;
}

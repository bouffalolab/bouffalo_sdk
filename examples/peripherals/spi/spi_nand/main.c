/* Copyright (c) 2026 Bouffalo Lab
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "chry_nandflash.h"
#include "chry_spi_port_bflb.h"

static chry_spi_bflb_port_t port;
static struct chry_spi_host host;
static chry_nandflash_t flash;
static uint8_t page[4096];

#if defined(CONFIG_SPI_NAND_EXAMPLE_TEST) && CONFIG_SPI_NAND_EXAMPLE_TEST
static int test_block(void)
{
    const nand_chip_param_t *chip = flash.chip;
    uint32_t block =
        CONFIG_SPI_NAND_EXAMPLE_TEST_BLOCK < 0 ? chip->block_count - 1U : (uint32_t)CONFIG_SPI_NAND_EXAMPLE_TEST_BLOCK;
    int error;

    if (block >= chip->block_count || !chip->bad_marker_pages || !chip->bad_marker_bytes ||
        chip->bad_marker_pages > chip->pages_per_block || chip->bad_marker_bytes > chip->spare_size ||
        chip->bad_marker_bytes > sizeof(page)) {
        return -CHRY_SPI_ERR_RANGE;
    }
    for (unsigned marker_page = 0; marker_page < chip->bad_marker_pages; marker_page++) {
        error = chry_nandflash_read(&flash, block, marker_page, chip->page_size, page, chip->bad_marker_bytes);
        if (error) {
            return error;
        }
        for (unsigned i = 0; i < chip->bad_marker_bytes; i++) {
            if (page[i] != 0xffU) {
                printf("Refuse factory-bad block %lu\r\n", (unsigned long)block);
                return -CHRY_SPI_ERR_INVAL;
            }
        }
    }
    error = chry_nandflash_erase(&flash, block);
    if (error) {
        return error;
    }
    for (unsigned i = 0; i < chip->page_size; i++) {
        page[i] = (uint8_t)(i * 17U + (i >> 8));
    }
    error = chry_nandflash_write(&flash, block, 0, 0, page, chip->page_size);
    if (!error) {
        memset(page, 0, chip->page_size);
        error = chry_nandflash_read(&flash, block, 0, 0, page, chip->page_size);
    }
    for (unsigned i = 0; !error && i < chip->page_size; i++) {
        if (page[i] != (uint8_t)(i * 17U + (i >> 8))) {
            error = -CHRY_SPI_ERR_IO;
        }
    }
    printf("Raw NAND block %lu: %s (%d)\r\n", (unsigned long)block, error ? "FAIL" : "PASS", error);
    return error;
}
#endif

int main(void)
{
    int error;

    port.spi = bflb_device_get_by_name("spi0");
    port.gpio = bflb_device_get_by_name("gpio");
    if (port.spi == NULL || port.gpio == NULL) {
        error = -CHRY_SPI_ERR_INVAL;
        goto done;
    }

    board_spi0_gpio_init();

    port.frequency = 8000000U;
    host.iomode = CHRY_SPI_IOMODE_SINGLE;
    host.format = CHRY_SPI_FORMAT_MODE0;
    host.dma_enable = false;
    host.user_data = &port;

    /* The port initializes SPI0 in 8-bit MSB-first polling mode. */
    error = chry_spi_init(&host);
    if (error) {
        goto done;
    }
    error = chry_nandflash_init(&flash, &host, CONFIG_CHERRYFLASH_SPI_CS_PIN, port.frequency);
    if (error) {
        goto done;
    }
    if (flash.chip->page_size > sizeof(page)) {
        error = -CHRY_SPI_ERR_SUPPORT;
        goto done;
    }

    printf("NAND %s: page=%lu spare=%u blocks=%lu pages_per_block=%u\r\n", flash.chip->name,
           (unsigned long)flash.chip->page_size, flash.chip->spare_size, (unsigned long)flash.chip->block_count,
           flash.chip->pages_per_block);
    error = chry_nandflash_read(&flash, 0, 0, 0, page, 16);
    if (error) {
        goto done;
    }
    printf("Read block 0 page 0:");
    for (unsigned i = 0; i < 16; i++) {
        printf(" %02x", page[i]);
    }
    printf("\r\n");

#if defined(CONFIG_SPI_NAND_EXAMPLE_TEST) && CONFIG_SPI_NAND_EXAMPLE_TEST
    error = test_block();
#endif

done:
    if (port.initialized) {
        int close_error = chry_spi_deinit(&host);

        if (!error) {
            error = close_error;
        }
    }
    printf("SPI NAND test %s (%d)\r\n", error ? "failed" : "success", error);
    printf("\r\ntest end\r\n");
    return error ? 1 : 0;
}

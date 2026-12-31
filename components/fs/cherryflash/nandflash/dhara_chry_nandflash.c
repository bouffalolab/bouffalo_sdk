/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "dhara_chry_nandflash.h"

static int dhara_chry_result(dhara_chry_nandflash_t *port, int ret, dhara_error_t *err)
{
    switch (ret) {
        case 0:
            return 0;
        case -CHRY_SPI_ERR_PROGRAM_FAIL:
        case -CHRY_SPI_ERR_ERASE_FAIL:
            dhara_set_error(err, DHARA_E_BAD_BLOCK);
            break;
        case -CHRY_SPI_ERR_ECC:
            dhara_set_error(err, DHARA_E_ECC);
            break;
        default:
            port->io_error = ret;
            dhara_set_error(err, DHARA_E_IO);
            break;
    }
    return -1;
}

int dhara_chry_nandflash_init(dhara_chry_nandflash_t *port, chry_nandflash_t *nandflash,
                              uint32_t start_block, uint32_t block_count,
                              uint8_t *page_buffer, uint32_t buffer_size)
{
    const nand_chip_param_t *chip;
    nand_spare_region_t region;
    uint32_t section;
    uint32_t offset;
    int ret;

    if (port == NULL || nandflash == NULL || nandflash->chip == NULL ||
        nandflash->host == NULL || page_buffer == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    chip = nandflash->chip;
    if (chip->page_size < 512U || (chip->page_size & (chip->page_size - 1U)) ||
        chip->pages_per_block < 2U || (chip->pages_per_block & (chip->pages_per_block - 1U)) ||
        !chip->bad_marker_pages || chip->bad_marker_pages > chip->pages_per_block ||
        !chip->bad_marker_bytes || chip->bad_marker_bytes > chip->spare_size) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (start_block >= chip->block_count || block_count <= DHARA_MAX_RETRIES ||
        block_count > chip->block_count - start_block ||
        buffer_size < chip->page_size + chip->spare_size) {
        return -CHRY_SPI_ERR_RANGE;
    }

    /* A programmed all-FF sector must still be distinguishable from a free page. */
    for (section = 0U; section < chip->spare_size; section++) {
        ret = chry_nandflash_spare_get_user(nandflash, section, &region);
        if (ret == -CHRY_SPI_ERR_RANGE) {
            break;
        }
        if (ret != 0) {
            return ret;
        }
        offset = region.offset;
        if (offset < chip->bad_marker_bytes) {
            offset = chip->bad_marker_bytes;
        }
        if (offset >= region.offset + region.length || offset >= chip->spare_size) {
            continue;
        }

        port->nand.log2_page_size = __builtin_ctz(chip->page_size);
        port->nand.log2_ppb = __builtin_ctz(chip->pages_per_block);
        port->nand.num_blocks = block_count;
        port->nandflash = nandflash;
        port->start_block = start_block;
        port->page_buffer = page_buffer;
        port->tag_offset = chip->page_size + offset;
        port->io_error = 0;
        return 0;
    }
    return -CHRY_SPI_ERR_SUPPORT;
}

int dhara_nand_is_bad(const struct dhara_nand *n, dhara_block_t b)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;
    const nand_chip_param_t *chip = port->nandflash->chip;
    int ret;

    if (port->io_error || b >= n->num_blocks) {
        return 1;
    }
    for (uint32_t page = 0; page < chip->bad_marker_pages; page++) {
        ret = chry_nandflash_read(port->nandflash, port->start_block + b, page,
                                  chip->page_size, port->page_buffer, chip->bad_marker_bytes);
        if (ret && ret != -CHRY_SPI_ERR_ECC) {
            port->io_error = ret;
            return 1;
        }
        for (uint32_t i = 0; i < chip->bad_marker_bytes; i++) {
            if (port->page_buffer[i] != 0xffU) {
                return 1;
            }
        }
    }
    return 0;
}

void dhara_nand_mark_bad(const struct dhara_nand *n, dhara_block_t b)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;
    const nand_chip_param_t *chip = port->nandflash->chip;
    int ret;

    if (port->io_error || b >= n->num_blocks) {
        return;
    }
    memset(port->page_buffer, 0, chip->bad_marker_bytes);
    for (uint32_t page = 0; page < chip->bad_marker_pages; page++) {
        ret = chry_nandflash_write(port->nandflash, port->start_block + b, page,
                                   chip->page_size, port->page_buffer, chip->bad_marker_bytes);
        if (ret && ret != -CHRY_SPI_ERR_PROGRAM_FAIL) {
            port->io_error = ret;
            return;
        }
    }
}

int dhara_nand_erase(const struct dhara_nand *n, dhara_block_t b, dhara_error_t *err)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;

    if (port->io_error || b >= n->num_blocks) {
        dhara_set_error(err, DHARA_E_IO);
        return -1;
    }
    return dhara_chry_result(port, chry_nandflash_erase(port->nandflash, port->start_block + b), err);
}

int dhara_nand_prog(const struct dhara_nand *n, dhara_page_t p, const uint8_t *data, dhara_error_t *err)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;
    const nand_chip_param_t *chip = port->nandflash->chip;
    uint32_t block = p >> n->log2_ppb;
    int ret;

    if (port->io_error || block >= n->num_blocks) {
        dhara_set_error(err, DHARA_E_IO);
        return -1;
    }
    if (data != port->page_buffer) {
        memcpy(port->page_buffer, data, chip->page_size);
    }
    memset(port->page_buffer + chip->page_size, 0xff, chip->spare_size);
    port->page_buffer[port->tag_offset] = 0;
    ret = chry_nandflash_write(port->nandflash, port->start_block + block,
                               p & (chip->pages_per_block - 1U), 0U, port->page_buffer,
                               chip->page_size + chip->spare_size);
    return dhara_chry_result(port, ret, err);
}

int dhara_nand_is_free(const struct dhara_nand *n, dhara_page_t p)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;
    const nand_chip_param_t *chip = port->nandflash->chip;
    uint32_t block = p >> n->log2_ppb;
    int ret;

    if (port->io_error || block >= n->num_blocks) {
        return 0;
    }
    ret = chry_nandflash_read(port->nandflash, port->start_block + block,
                              p & (chip->pages_per_block - 1U), 0U, port->page_buffer,
                              chip->page_size + chip->spare_size);
    if (dhara_chry_result(port, ret, NULL)) {
        return 0;
    }
    for (uint32_t i = 0; i <= port->tag_offset; i++) {
        if (port->page_buffer[i] != 0xffU) {
            return 0;
        }
    }
    return 1;
}

int dhara_nand_read(const struct dhara_nand *n, dhara_page_t p, size_t offset, size_t length,
                    uint8_t *data, dhara_error_t *err)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;
    const nand_chip_param_t *chip = port->nandflash->chip;
    uint32_t block = p >> n->log2_ppb;
    int ret;

    if (port->io_error || block >= n->num_blocks || offset > chip->page_size ||
        length > chip->page_size - offset) {
        dhara_set_error(err, DHARA_E_IO);
        return -1;
    }
    ret = chry_nandflash_read(port->nandflash, port->start_block + block,
                              p & (chip->pages_per_block - 1U), offset, port->page_buffer, length);
    if (!ret && data != port->page_buffer) {
        memcpy(data, port->page_buffer, length);
    }
    return dhara_chry_result(port, ret, err);
}

int dhara_nand_copy(const struct dhara_nand *n, dhara_page_t src, dhara_page_t dst, dhara_error_t *err)
{
    dhara_chry_nandflash_t *port = (dhara_chry_nandflash_t *)n;

    if (dhara_nand_read(n, src, 0, port->nandflash->chip->page_size, port->page_buffer, err)) {
        return -1;
    }
    return dhara_nand_prog(n, dst, port->page_buffer, err);
}

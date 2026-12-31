/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define W25N01GV_SR1_WP_E  (1U << 1) /* Hardware write protection; disables quad I/O. */
#define W25N01GV_SR1_TB    (1U << 2) /* Top/bottom protection selection. */
#define W25N01GV_SR1_BP0   (1U << 3) /* Block-protect bit 0. */
#define W25N01GV_SR1_BP1   (1U << 4) /* Block-protect bit 1. */
#define W25N01GV_SR1_BP2   (1U << 5) /* Block-protect bit 2. */
#define W25N01GV_SR1_BP3   (1U << 6) /* Block-protect bit 3. */
#define W25N01GV_SR2_BUF   (1U << 3) /* Page-buffer read mode. */
#define W25N01GV_SR2_ECC_E (1U << 4) /* Internal ECC enable. */

static int winbond_ecc_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    switch (status & NAND_ECC_STATUS_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return nandflash->chip->ecc_strength;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

static int winbond_ecc_8bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    (void)nandflash;
    switch (status & NAND_ECC_STATUS_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return NAND_ECC_CORRECTED_4_BITS;
        case NAND_ECC_STATUS_CORRECTED_HIGH:
            return NAND_ECC_CORRECTED_8_BITS;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

static int winbond_ecc_4bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    (void)nandflash;
    switch (status & NAND_ECC_STATUS_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return NAND_ECC_CORRECTED_1_BITS;
        case NAND_ECC_STATUS_CORRECTED_HIGH:
            return NAND_ECC_CORRECTED_4_BITS;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

/* W25N01GVZEIG.pdf, Figure 2: bytes 0..7 of each 16-byte spare sector.
 * Bytes 0..3 have no ECC protection; bytes 4..7 are ECC protected.
 * Bytes 8..15 contain ECC parity and are excluded.
 */
static int winbond_spare_w25n01gv_get_user(const nand_chip_param_t *chip, uint32_t section,
                                           nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 4U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section;
    region->length = 8U;
    return 0;
}

static int winbond_spare_16x12_get_user(const nand_chip_param_t *chip, uint32_t section,
                                        nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 4U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section + 4U;
    region->length = 12U;
    return 0;
}

static int winbond_spare_16x8_4_get_user(const nand_chip_param_t *chip, uint32_t section,
                                         nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 4U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section + 8U;
    region->length = 4U;
    return 0;
}

static const nand_chip_param_t winbond_chips[] = {
    /* W25N01GVZEIG.pdf, Rev. L:
     * sections 3, 7.1.2, 7.2.4/5, 7.3.2, 8.1/2 and 9.6.
     * Force BUF=1: IG/IT variants have different power-on BUF defaults.
     * ECC code 11b is only defined for continuous reads; reserved with BUF=1.
     */
    {
        .name = "W25N01GV",
        .id = { 0xEFU, 0xAAU, 0x21U },
        .id_len = 3U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_2_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_4_4_3B,
        .read_quad_dummy_bytes = 2U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = winbond_spare_w25n01gv_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .ecc_strength = 1U,
        .max_spi_hz = 104000000U,
        .configuration_mask = W25N01GV_SR2_BUF | W25N01GV_SR2_ECC_E,
        .configuration_value = W25N01GV_SR2_BUF | W25N01GV_SR2_ECC_E,
        .protection_mask = W25N01GV_SR1_WP_E | W25N01GV_SR1_TB | W25N01GV_SR1_BP0 | W25N01GV_SR1_BP1 | W25N01GV_SR1_BP2 | W25N01GV_SR1_BP3,
        .ecc_get_status = winbond_ecc_get_status,
        .program_max_us = 700U,
        .erase_max_us = 10000U,
    },

    {
        .name = "W25N02KV",
        .id = { 0xEFU, 0xAAU, 0x22U },
        .id_len = 3U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .max_spi_hz = 10000000U,
        .protection_mask = 0xFFU,
        .program_max_us = 10000U,
        .erase_max_us = 100000U,
        .page_size = 2048U,
        .spare_size = 128U,
        .spare_get_user = winbond_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .ecc_get_status = winbond_ecc_8bit_get_status,
    },
    {
        .name = "W25N04KV",
        .id = { 0xEFU, 0xAAU, 0x23U },
        .id_len = 3U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .max_spi_hz = 10000000U,
        .protection_mask = 0xFFU,
        .program_max_us = 10000U,
        .erase_max_us = 100000U,
        .page_size = 2048U,
        .spare_size = 128U,
        .spare_get_user = winbond_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 4096U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .ecc_get_status = winbond_ecc_8bit_get_status,
    },
    {
        .name = "W25N01KV",
        .id = { 0xEFU, 0xAEU, 0x21U },
        .id_len = 3U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .max_spi_hz = 10000000U,
        .protection_mask = 0xFFU,
        .program_max_us = 10000U,
        .erase_max_us = 100000U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = winbond_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 4U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .ecc_get_status = winbond_ecc_4bit_get_status,
    },
    {
        .name = "W25N02KW",
        .id = { 0xEFU, 0xBAU, 0x22U },
        .id_len = 3U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .max_spi_hz = 10000000U,
        .protection_mask = 0xFFU,
        .program_max_us = 10000U,
        .erase_max_us = 100000U,
        .page_size = 2048U,
        .spare_size = 128U,
        .spare_get_user = winbond_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .ecc_get_status = winbond_ecc_8bit_get_status,
    },
    {
        .name = "W25N02JW",
        .id = { 0xEFU, 0xBFU, 0x22U },
        .id_len = 3U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .max_spi_hz = 10000000U,
        .protection_mask = 0xFFU,
        .program_max_us = 10000U,
        .erase_max_us = 100000U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = winbond_spare_16x8_4_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 1U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_BUFFER,
        .ecc_get_status = winbond_ecc_get_status,
    },
};

const nand_chip_table_t winbond_nand_chip_table = {
    .chips = winbond_chips,
    .count = sizeof(winbond_chips) / sizeof(winbond_chips[0]),
};

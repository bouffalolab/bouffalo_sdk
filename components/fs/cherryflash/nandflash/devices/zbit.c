/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define ZB35Q01A_PROTECTION_CMP (1U << 1) /* Protection complement selection. */
#define ZB35Q01A_PROTECTION_INV (1U << 2) /* Protection range inversion. */
#define ZB35Q01A_PROTECTION_BP0 (1U << 3) /* Block-protect bit 0. */
#define ZB35Q01A_PROTECTION_BP1 (1U << 4) /* Block-protect bit 1. */
#define ZB35Q01A_PROTECTION_BP2 (1U << 5) /* Block-protect bit 2. */
#define ZB35Q01A_FEATURE_QE     (1U << 0) /* Quad I/O enable. */
#define ZB35Q01A_FEATURE_ECC_EN (1U << 4) /* Internal ECC enable. */

static int zbit_ecc_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int zbit_ecc_zb35q01a_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    if ((status & NAND_ECC_STATUS_MASK) == NAND_ECC_STATUS_CORRECTED_HIGH) {
        return NAND_ECC_CORRECTED_8_BITS;
    }

    return zbit_ecc_get_status(nandflash, status);
}

static int zbit_ecc_8bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

/* ZB35Q01A manual, Table 13-6: three user bytes per 16-byte spare sector. */
static int zbit_spare_zb35q01a_get_user(const nand_chip_param_t *chip, uint32_t section,
                                        nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 4U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section + 0U;
    region->length = 3U;
    return 0;
}

static int zbit_spare_16x16_get_user(const nand_chip_param_t *chip, uint32_t section,
                                     nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 4U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section + 0U;
    region->length = 16U;
    return 0;
}

static int zbit_spare_zbit_c_get_user(const nand_chip_param_t *chip, uint32_t section,
                                      nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 1U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 0U;
    region->length = 51U;
    return 0;
}

static const nand_chip_param_t zbit_chips[] = {
    /* ZB35Q01A.pdf:
     * sections 1, 5, 8/9, 13.1/3/4 and 16.2/3.
     * READ ID requires address 00h; unlike a dummy phase, it must be driven.
     * Table 5-1 accepts both C4h and 34h for quad random program load.
     * ECC code 11b means eight corrected bits, not an uncorrectable error.
     */
    {
        .name = "ZB35Q01A",
        .id = { 0x5EU, 0x41U },
        .id_len = 2U,
        .id_address_bytes = 1U,
        .id_dummy_cycles = 0U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_2_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_4_4_3B,
        .read_quad_dummy_bytes = 1U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = zbit_spare_zb35q01a_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .ecc_strength = 8U,
        .max_spi_hz = 90000000U,
        .configuration_mask = ZB35Q01A_FEATURE_QE | ZB35Q01A_FEATURE_ECC_EN,
        .configuration_value = ZB35Q01A_FEATURE_QE | ZB35Q01A_FEATURE_ECC_EN,
        .protection_mask = ZB35Q01A_PROTECTION_CMP | ZB35Q01A_PROTECTION_INV | ZB35Q01A_PROTECTION_BP0 | ZB35Q01A_PROTECTION_BP1 | ZB35Q01A_PROTECTION_BP2,
        .ecc_get_status = zbit_ecc_zb35q01a_get_status,
        .program_max_us = 1000U,
        .erase_max_us = 5000U,
    },

    {
        .name = "ZB35Q01B",
        .id = { 0x5EU, 0xa1U },
        .id_len = 2U,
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
        .spare_get_user = zbit_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = zbit_ecc_get_status,
    },
    {
        .name = "ZB35Q02B",
        .id = { 0x5EU, 0xa2U },
        .id_len = 2U,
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
        .spare_get_user = zbit_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = zbit_ecc_get_status,
    },
    {
        .name = "ZB35Q01C",
        .id = { 0x5EU, 0xc1U },
        .id_len = 2U,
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
        .spare_get_user = zbit_spare_zbit_c_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = zbit_ecc_8bit_get_status,
    },
    {
        .name = "ZB35Q02C",
        .id = { 0x5EU, 0xc2U },
        .id_len = 2U,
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
        .spare_get_user = zbit_spare_zbit_c_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = zbit_ecc_8bit_get_status,
    },
    {
        .name = "ZB35Q04C",
        .id = { 0x5EU, 0xc3U },
        .id_len = 2U,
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
        .spare_get_user = zbit_spare_zbit_c_get_user,
        .pages_per_block = 128U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = zbit_ecc_8bit_get_status,
    },
};

const nand_chip_table_t zbit_nand_chip_table = {
    .chips = zbit_chips,
    .count = sizeof(zbit_chips) / sizeof(zbit_chips[0]),
};

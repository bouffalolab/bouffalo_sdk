/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define MK_ECC_EXT_STATUS_REG (0xD0U)
#define MK_ECC_EXT_COUNT_MASK (3U)

static int mk_ecc_8bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int mk_ecc_mk_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    uint8_t extra;
    int ret;

    if ((status & NAND_ECC_STATUS_MASK) != NAND_ECC_STATUS_CORRECTED) {
        return mk_ecc_8bit_get_status(nandflash, status);
    }
    ret = chry_nandflash_get_feature(nandflash, MK_ECC_EXT_STATUS_REG, &extra);
    if (ret) {
        return ret;
    }

    return NAND_ECC_CORRECTED_4_BITS + (extra & MK_ECC_EXT_COUNT_MASK);
}

static int mk_spare_16x16_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static int mk_spare_mk4_get_user(const nand_chip_param_t *chip, uint32_t section,
                                 nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 8U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section + 0U;
    region->length = 16U;
    return 0;
}

static const nand_chip_param_t mk_chips[] = {
    {
        .name = "MKSV1GIL-AE",
        .id = { 0xF2U, 0x0AU },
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
        .spare_size = 128U,
        .spare_get_user = mk_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = mk_ecc_mk_get_status,
    },
    {
        .name = "MKSV2GIL-AE",
        .id = { 0xF2U, 0x0BU },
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
        .spare_size = 128U,
        .spare_get_user = mk_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = mk_ecc_mk_get_status,
    },
    {
        .name = "MKSV4GIL-AE",
        .id = { 0xF2U, 0x0CU },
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
        .page_size = 4096U,
        .spare_size = 256U,
        .spare_get_user = mk_spare_mk4_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = mk_ecc_mk_get_status,
    },
};

const nand_chip_table_t mk_nand_chip_table = {
    .chips = mk_chips,
    .count = sizeof(mk_chips) / sizeof(mk_chips[0]),
};

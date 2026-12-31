/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define GIGADEVICE_ECC_EXT_STATUS_REG (0xF0U)
#define GIGADEVICE_ECC_EXT_COUNT_SHIFT (4)
#define GIGADEVICE_ECC_EXT_COUNT_MASK (3U)

static int gigadevice_ecc_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int gigadevice_ecc_8bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int gigadevice_ecc_gd05_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    uint8_t extra;
    int ret;

    if ((status & NAND_ECC_STATUS_MASK) != NAND_ECC_STATUS_CORRECTED) {
        return gigadevice_ecc_8bit_get_status(nandflash, status);
    }
    ret = chry_nandflash_get_feature(nandflash, GIGADEVICE_ECC_EXT_STATUS_REG, &extra);
    if (ret) {
        return ret;
    }

    return NAND_ECC_CORRECTED_4_BITS + ((extra >> GIGADEVICE_ECC_EXT_COUNT_SHIFT) & GIGADEVICE_ECC_EXT_COUNT_MASK);
}

static int gigadevice_spare_16x12_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static int gigadevice_spare_16x16_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static const nand_chip_param_t gigadevice_chips[] = {
    {
        .name = "GD5F05M7UE",
        .id = { 0xC8U, 0x90U },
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
        .spare_get_user = gigadevice_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 512U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_gd05_get_status,
    },
    {
        .name = "GD5F2GM7UE",
        .id = { 0xC8U, 0x92U },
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
        .spare_get_user = gigadevice_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_8bit_get_status,
    },
    {
        .name = "GD5F4GM8UE",
        .id = { 0xC8U, 0x95U },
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
        .spare_get_user = gigadevice_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 4096U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_8bit_get_status,
    },
    {
        .name = "GD5F1GQ5UE",
        .id = { 0xC8U, 0x51U },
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
        .spare_get_user = gigadevice_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 4U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_get_status,
    },
    {
        .name = "GD5F1GM7UE",
        .id = { 0xC8U, 0x91U },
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
        .spare_get_user = gigadevice_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_8bit_get_status,
    },
    {
        .name = "GD5F2GQ5UE",
        .id = { 0xC8U, 0x52U },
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
        .spare_get_user = gigadevice_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 4U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_get_status,
    },
    {
        .name = "GD5F1GQ5REYIGR",
        .id = { 0xC8U, 0x41U },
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
        .spare_get_user = gigadevice_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 4U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = gigadevice_ecc_get_status,
    },
};

const nand_chip_table_t gigadevice_nand_chip_table = {
    .chips = gigadevice_chips,
    .count = sizeof(gigadevice_chips) / sizeof(gigadevice_chips[0]),
};

/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define FORESEE_ECC_COUNT_SHIFT (4)
#define FORESEE_ECC_COUNT_CLEAN (0U)
#define FORESEE_ECC_COUNT_UNCORRECTABLE (7U)
#define FORESEE_ECC_COUNT_BASE (2)

static int foresee_ecc_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int foresee_ecc_1bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    (void)nandflash;
    switch (status & NAND_ECC_STATUS_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return NAND_ECC_CORRECTED_1_BITS;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

static int foresee_ecc_foresee_b_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    uint8_t count;

    (void)nandflash;
    count = (status & NAND_ECC_STATUS_3BIT_MASK) >> FORESEE_ECC_COUNT_SHIFT;
    if (count == FORESEE_ECC_COUNT_UNCORRECTABLE) {
        return -CHRY_SPI_ERR_ECC;
    }

    return count == FORESEE_ECC_COUNT_CLEAN ? NAND_ECC_NO_BITFLIPS : count + FORESEE_ECC_COUNT_BASE;
}

static int foresee_spare_16x16_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static const nand_chip_param_t foresee_chips[] = {
    {
        .name = "F35SQA512M",
        .id = { 0xCDU, 0x70U },
        .id_len = 2U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .bad_marker_pages = 2U,
        .bad_marker_bytes = 1U,
        .ecc_step_size = 512U,
        .max_spi_hz = 10000000U,
        .protection_mask = 0xFFU,
        .program_max_us = 10000U,
        .erase_max_us = 100000U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = foresee_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 512U,
        .ecc_strength = 1U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = foresee_ecc_get_status,
    },
    {
        .name = "F35SQA001G",
        .id = { 0xCDU, 0x71U },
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
        .spare_get_user = foresee_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 1U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = foresee_ecc_get_status,
    },
    {
        .name = "F35SQA002G",
        .id = { 0xCDU, 0x72U },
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
        .spare_get_user = foresee_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 1U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = foresee_ecc_get_status,
    },
    {
        .name = "FS35ND04G",
        .id = { 0xCDU, 0xECU },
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
        .spare_get_user = foresee_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 4096U,
        .ecc_strength = 4U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = foresee_ecc_get_status,
    },
    {
        .name = "F35SQB004G",
        .id = { 0xCDU, 0x53U },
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
        .spare_size = 128U,
        .spare_get_user = foresee_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 2048U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = foresee_ecc_foresee_b_get_status,
    },
    {
        .name = "FS35ND01G",
        .id = { 0xCDU, 0xEAU },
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
        .spare_get_user = foresee_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 4U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = foresee_ecc_1bit_get_status,
    },
};

const nand_chip_table_t foresee_nand_chip_table = {
    .chips = foresee_chips,
    .count = sizeof(foresee_chips) / sizeof(foresee_chips[0]),
};

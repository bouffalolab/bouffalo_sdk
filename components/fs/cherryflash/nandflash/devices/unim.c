/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

static int unim_ecc_unim_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    switch (status & NAND_ECC_STATUS_3BIT_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return NAND_ECC_CORRECTED_1_BITS;
        case NAND_ECC_STATUS_CORRECTED_HIGH:
            return NAND_ECC_CORRECTED_10_BITS;
        case NAND_ECC_STATUS_CORRECTED_EXTENDED:
            return nandflash->chip->ecc_strength;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

static int unim_spare_16x16_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static const nand_chip_param_t unim_chips[] = {
    {
        .name = "UM19C0HISW",
        .id = { 0xB0U, 0x1CU },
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
        .spare_size = 152U,
        .spare_get_user = unim_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 13U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = unim_ecc_unim_get_status,
    },
};

const nand_chip_table_t unim_nand_chip_table = {
    .chips = unim_chips,
    .count = sizeof(unim_chips) / sizeof(unim_chips[0]),
};

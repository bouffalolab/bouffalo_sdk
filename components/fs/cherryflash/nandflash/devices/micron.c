/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

static int micron_ecc_3bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    (void)nandflash;
    switch (status & NAND_ECC_STATUS_3BIT_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return NAND_ECC_CORRECTED_3_BITS;
        case NAND_ECC_STATUS_CORRECTED_HIGH:
            return NAND_ECC_CORRECTED_6_BITS;
        case NAND_ECC_STATUS_CORRECTED_EXTENDED:
            return NAND_ECC_CORRECTED_8_BITS;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

static int micron_spare_micron_get_user(const nand_chip_param_t *chip, uint32_t section,
                                        nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 1U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 32U;
    region->length = 32U;
    return 0;
}

static const nand_chip_param_t micron_chips[] = {
    {
        .name = "MT29F1G01ABAFD",
        .id = { 0x2cU, 0x14U },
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
        .spare_get_user = micron_spare_micron_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC,
        .configuration_value = NAND_CONFIGURATION_ECC,
        .ecc_get_status = micron_ecc_3bit_get_status,
    },
};

const nand_chip_table_t micron_nand_chip_table = {
    .chips = micron_chips,
    .count = sizeof(micron_chips) / sizeof(micron_chips[0]),
};

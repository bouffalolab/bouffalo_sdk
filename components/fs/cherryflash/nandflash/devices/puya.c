/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define P25N10H_PROTECTION_CMP (1U << 1) /* Protection complement selection. */
#define P25N10H_PROTECTION_INV (1U << 2) /* Protection range inversion. */
#define P25N10H_PROTECTION_BP0 (1U << 3) /* Block-protect bit 0. */
#define P25N10H_PROTECTION_BP1 (1U << 4) /* Block-protect bit 1. */
#define P25N10H_PROTECTION_BP2 (1U << 5) /* Block-protect bit 2. */
#define P25N10H_OTP_QE         (1U << 0) /* Quad I/O enable. */
#define P25N10H_OTP_ECC_ENABLE (1U << 4) /* Internal ECC enable. */

static int puya_ecc_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int puya_ecc_puya_get_status(struct chry_nandflash *nandflash, uint8_t status)
{
    switch (status & NAND_ECC_STATUS_3BIT_MASK) {
        case NAND_ECC_STATUS_CLEAN:
            return NAND_ECC_NO_BITFLIPS;
        case NAND_ECC_STATUS_CORRECTED:
            return NAND_ECC_CORRECTED_4_BITS;
        case NAND_ECC_STATUS_CORRECTED_HIGH:
            return NAND_ECC_CORRECTED_8_BITS;
        case NAND_ECC_STATUS_CORRECTED_EXTENDED:
            return nandflash->chip->ecc_strength;
        default:
            return -CHRY_SPI_ERR_ECC;
    }
}

/* P25N10H 20180727, Table 3.7: M2 (0..3) and M1 (4..7) in each sector.
 * Only M1 is ECC protected; R1 (8..15) is reserved and excluded.
 */
static int puya_spare_p25n10h_get_user(const nand_chip_param_t *chip, uint32_t section,
                                       nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 4U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 16U * section + 0U;
    region->length = 8U;
    return 0;
}

static int puya_spare_16x16_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static const nand_chip_param_t puya_chips[] = {
    /* PUYA_P25N10H_Datasheet_20180727.pdf:
     * sections 1, 3.2/3/4/6/7/11/12 and Table 4.6/4.7.
     * The supplied manual lists x1/x2/x4 output reads, without BBh/EBh.
     */
    {
        .name = "P25N10H",
        .id = { 0xE5U, 0x71U },
        .id_len = 2U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_1_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_1_4_3B,
        .read_quad_dummy_bytes = 1U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = puya_spare_p25n10h_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .ecc_strength = 4U,
        .max_spi_hz = 104000000U,
        .configuration_mask = P25N10H_OTP_QE | P25N10H_OTP_ECC_ENABLE,
        .configuration_value = P25N10H_OTP_QE | P25N10H_OTP_ECC_ENABLE,
        .protection_mask = P25N10H_PROTECTION_CMP | P25N10H_PROTECTION_INV | P25N10H_PROTECTION_BP0 | P25N10H_PROTECTION_BP1 | P25N10H_PROTECTION_BP2,
        .ecc_get_status = puya_ecc_get_status,
        .program_max_us = 700U,
        .erase_max_us = 10000U,
    },

    {
        .name = "P25N01GHA",
        .id = { 0x85U, 0x2AU },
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
        .spare_get_user = puya_spare_16x16_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 13U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = puya_ecc_puya_get_status,
    },
};

const nand_chip_table_t puya_nand_chip_table = {
    .chips = puya_chips,
    .count = sizeof(puya_chips) / sizeof(puya_chips[0]),
};

/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

#define FM25S01A_SR1_WPE   (1U << 1) /* Hardware write protection; disables quad I/O. */
#define FM25S01A_SR1_TB    (1U << 2) /* Top/bottom protection selection. */
#define FM25S01A_SR1_BP0   (1U << 3) /* Block-protect bit 0. */
#define FM25S01A_SR1_BP1   (1U << 4) /* Block-protect bit 1. */
#define FM25S01A_SR1_BP2   (1U << 5) /* Block-protect bit 2. */
#define FM25S01A_SR1_BP3   (1U << 6) /* Block-protect bit 3. */
#define FM25S01A_SR2_ECC_E (1U << 4) /* Internal ECC enable. */

static int fudanmicro_ecc_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

static int fudanmicro_ecc_3bit_get_status(struct chry_nandflash *nandflash, uint8_t status)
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

/* FM25S01A V1.3, Table 14: all 64 spare bytes are available to the host.
 * ECC parity is stored in additional, host-inaccessible space.
 */
static int fudanmicro_spare_fm25s01a_get_user(const nand_chip_param_t *chip, uint32_t section,
                                              nand_spare_region_t *region)
{
    if (chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (section >= 1U) {
        return -CHRY_SPI_ERR_RANGE;
    }

    region->offset = 0U;
    region->length = 64U;
    return 0;
}

static int fudanmicro_spare_16x12_get_user(const nand_chip_param_t *chip, uint32_t section,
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

static const nand_chip_param_t fudanmicro_chips[] = {
    /* FMSH_FM25S01A_Datasheet_V1.3.pdf:
     * sections 1/3, 8.1/2/3, 9.1, 12 and 13.5/6.
     * Table 8 note 7 specifies A1h/E4h; this entry is not FM25S01BI3.
     * There is no QE bit in B0h. WPE in A0h must be clear for quad I/O.
     */
    {
        .name = "FM25S01A",
        .id = { 0xA1U, 0xE4U },
        .id_len = 2U,
        .id_address_bytes = 0U,
        .id_dummy_cycles = 8U,
        .read_dual_opcode = NANDFLASH_CMD_FAST_READ_1_2_2_3B,
        .read_quad_opcode = NANDFLASH_CMD_FAST_READ_1_4_4_3B,
        .read_quad_dummy_bytes = 2U,
        .page_size = 2048U,
        .spare_size = 64U,
        .spare_get_user = fudanmicro_spare_fm25s01a_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .bad_marker_pages = 1U,
        .bad_marker_bytes = 2U,
        .ecc_step_size = 512U,
        .ecc_strength = 1U,
        .max_spi_hz = 104000000U,
        .configuration_mask = FM25S01A_SR2_ECC_E,
        .configuration_value = FM25S01A_SR2_ECC_E,
        .protection_mask = FM25S01A_SR1_WPE | FM25S01A_SR1_TB | FM25S01A_SR1_BP0 | FM25S01A_SR1_BP1 | FM25S01A_SR1_BP2 | FM25S01A_SR1_BP3,
        .ecc_get_status = fudanmicro_ecc_get_status,
        .program_max_us = 900U,
        .erase_max_us = 10000U,
    },

    {
        .name = "FM25S01BI3",
        .id = { 0xA1U, 0xD4U },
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
        .spare_get_user = fudanmicro_spare_16x12_get_user,
        .pages_per_block = 64U,
        .block_count = 1024U,
        .ecc_strength = 8U,
        .configuration_mask = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .configuration_value = NAND_CONFIGURATION_ECC | NAND_CONFIGURATION_QUAD,
        .ecc_get_status = fudanmicro_ecc_3bit_get_status,
    },
};

const nand_chip_table_t fudanmicro_nand_chip_table = {
    .chips = fudanmicro_chips,
    .count = sizeof(fudanmicro_chips) / sizeof(fudanmicro_chips[0]),
};

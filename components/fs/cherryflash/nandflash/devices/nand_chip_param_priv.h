/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef NAND_CHIP_PARAM_PRIV_H
#define NAND_CHIP_PARAM_PRIV_H

#include "chry_nandflash.h"
#include "nandflash_def.h"

#define NAND_ECC_STATUS_MASK      (0x30U)
#define NAND_ECC_STATUS_CLEAN              (0x00U)
#define NAND_ECC_STATUS_CORRECTED          (0x10U)
#define NAND_ECC_STATUS_UNCORRECTABLE      (0x20U)
#define NAND_ECC_STATUS_CORRECTED_HIGH     (0x30U)
#define NAND_ECC_STATUS_CORRECTED_EXTENDED (0x50U)
#define NAND_ECC_STATUS_3BIT_MASK          (0x70U)
#define NAND_ECC_NO_BITFLIPS               (0)
#define NAND_ECC_CORRECTED_1_BITS (1)
#define NAND_ECC_CORRECTED_3_BITS (3)
#define NAND_ECC_CORRECTED_4_BITS (4)
#define NAND_ECC_CORRECTED_6_BITS (6)
#define NAND_ECC_CORRECTED_8_BITS (8)
#define NAND_ECC_CORRECTED_9_BITS (9)
#define NAND_ECC_CORRECTED_10_BITS (10)
#define NAND_ECC_CORRECTED_12_BITS (12)
#define NAND_ECC_CORRECTED_14_BITS (14)
#define NAND_CONFIGURATION_ECC    (0x10U)
#define NAND_CONFIGURATION_QUAD   (0x01U)
#define NAND_CONFIGURATION_BUFFER (0x08U)


extern const nand_chip_table_t winbond_nand_chip_table;
extern const nand_chip_table_t zbit_nand_chip_table;
extern const nand_chip_table_t fudanmicro_nand_chip_table;
extern const nand_chip_table_t puya_nand_chip_table;
extern const nand_chip_table_t gigadevice_nand_chip_table;
extern const nand_chip_table_t xtx_nand_chip_table;
extern const nand_chip_table_t foresee_nand_chip_table;
extern const nand_chip_table_t toshiba_nand_chip_table;
extern const nand_chip_table_t micron_nand_chip_table;
extern const nand_chip_table_t esmt_nand_chip_table;
extern const nand_chip_table_t etron_nand_chip_table;
extern const nand_chip_table_t umtek_nand_chip_table;
extern const nand_chip_table_t xincun_nand_chip_table;
extern const nand_chip_table_t unim_nand_chip_table;
extern const nand_chip_table_t mk_nand_chip_table;

#endif /* NAND_CHIP_PARAM_PRIV_H */

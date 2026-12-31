/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nand_chip_param_priv.h"

const nand_chip_table_t *const nand_chip_tables[] = {
    &winbond_nand_chip_table,
    &zbit_nand_chip_table,
    &fudanmicro_nand_chip_table,
    &puya_nand_chip_table,
    &gigadevice_nand_chip_table,
    &xtx_nand_chip_table,
    &foresee_nand_chip_table,
    &toshiba_nand_chip_table,
    &micron_nand_chip_table,
    &esmt_nand_chip_table,
    &etron_nand_chip_table,
    &umtek_nand_chip_table,
    &xincun_nand_chip_table,
    &unim_nand_chip_table,
    &mk_nand_chip_table,
};

const uint32_t nand_chip_table_count = sizeof(nand_chip_tables) / sizeof(nand_chip_tables[0]);

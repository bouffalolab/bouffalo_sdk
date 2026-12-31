/* Copyright (c) 2026 Bouffalo Lab
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef FATFS_SPI_NAND_H
#define FATFS_SPI_NAND_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Configure the board SPI0 pins before registering DEV_FLASH (/flash).
 * CONFIG_CHERRYFLASH_SPI_CS_PIN selects the active-low software CS GPIO.
 * Registration is idempotent and only installs callbacks. FatFs initializes
 * SPI0, the NAND chip and Dhara on its first disk_initialize call. The port
 * owns the device and buffers; one NAND page is one logical sector.
 * It never formats or erases the device during initialization.
 */
int fatfs_spi_nand_driver_register(void);

/* Stop filesystem users and unmount before unregistering. Close synchronizes
 * pending data before releasing SPI0. Failure retains the remaining resources
 * for a later retry. Successful and repeated unregistration return zero;
 * failures return a negative CHRY_SPI_ERR_* / DHARA_CHRY_NANDFLASH_ERR_* code.
 */
int fatfs_spi_nand_driver_unregister(void);

/* True only for an initialized, healthy Dhara map with no logical sectors.
 * This query does not initialize, format or change the device.
 */
bool fatfs_spi_nand_is_empty(void);

#ifdef __cplusplus
}
#endif

#endif

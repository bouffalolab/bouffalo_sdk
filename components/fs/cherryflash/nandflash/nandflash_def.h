/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef NANDFLASH_DEF_H
#define NANDFLASH_DEF_H

#include <stdint.h>

/* x_y_z: command/address/data line counts.
 * 3B/4B identify the read-command formats, following flash datasheet naming;
 * they must not be used as the SPI NAND column-address byte count.
 * PAGE_DATA_READ_INTO_CACHE loads a page into the data buffer. READ and
 * FAST_READ return buffer data.
 * PROGRAM_DATA_LOAD updates the buffer; PROGRAM_EXECUTE writes
 * it to the array. Column/row framing, dummy clocks and READ_JEDEC_ID framing
 * must be configured for the device.
 * Sources: ../W25N01GVZEIG.pdf, sections 8.1.2/8.1.3 and 8.2.15..8.2.25;
 * ../SPI_NAND-ZB35Q01A-page_（2K+64Bytes）-8bit_ecc.pdf, Table 5-1.
 * The 4B read forms are listed by W25N01GV, not by ZB35Q01A. They must
 * be selected from device capabilities, not assumed from a NAND device ID.
 * Device-specific BBM, ECC, OTP/protection layouts and extra opcodes omitted.
 */
#define NANDFLASH_CMD_RESET                         (0xFFU)
#define NANDFLASH_CMD_READ_JEDEC_ID                 (0x9FU)
#define NANDFLASH_CMD_WRITE_ENABLE                  (0x06U)
#define NANDFLASH_CMD_WRITE_DISABLE                 (0x04U)
#define NANDFLASH_CMD_GET_FEATURE                   (0x0FU)
#define NANDFLASH_CMD_SET_FEATURE                   (0x1FU)
#define NANDFLASH_CMD_PAGE_DATA_READ_INTO_CACHE_3B  (0x13U)
#define NANDFLASH_CMD_READ_1_1_1_3B                 (0x03U)
#define NANDFLASH_CMD_FAST_READ_1_1_1_3B            (0x0BU)
#define NANDFLASH_CMD_FAST_READ_1_1_1_4B            (0x0CU)
#define NANDFLASH_CMD_FAST_READ_1_1_2_3B            (0x3BU)
#define NANDFLASH_CMD_FAST_READ_1_1_2_4B            (0x3CU)
#define NANDFLASH_CMD_FAST_READ_1_2_2_3B            (0xBBU)
#define NANDFLASH_CMD_FAST_READ_1_2_2_4B            (0xBCU)
#define NANDFLASH_CMD_FAST_READ_1_1_4_3B            (0x6BU)
#define NANDFLASH_CMD_FAST_READ_1_1_4_4B            (0x6CU)
#define NANDFLASH_CMD_FAST_READ_1_4_4_3B            (0xEBU)
#define NANDFLASH_CMD_FAST_READ_1_4_4_4B            (0xECU)
#define NANDFLASH_CMD_PROGRAM_DATA_LOAD             (0x02U)
#define NANDFLASH_CMD_QUAD_PROGRAM_DATA_LOAD        (0x32U)
#define NANDFLASH_CMD_RANDOM_PROGRAM_DATA_LOAD      (0x84U)
#define NANDFLASH_CMD_QUAD_RANDOM_PROGRAM_DATA_LOAD (0x34U)
#define NANDFLASH_CMD_PROGRAM_EXECUTE_3B            (0x10U)
#define NANDFLASH_CMD_BLOCK_ERASE_3B                (0xD8U)

/* Common feature addresses. Register layouts vary between manufacturers. */
#define NANDFLASH_FEATURE_BLOCK_LOCK    (0xA0U)
#define NANDFLASH_FEATURE_CONFIGURATION (0xB0U)
#define NANDFLASH_FEATURE_STATUS        (0xC0U)

#define NANDFLASH_STATUS_BUSY         (1U << 0)
#define NANDFLASH_STATUS_WEL          (1U << 1)
#define NANDFLASH_STATUS_ERASE_FAIL   (1U << 2)
#define NANDFLASH_STATUS_PROGRAM_FAIL (1U << 3)

#endif /* NANDFLASH_DEF_H */

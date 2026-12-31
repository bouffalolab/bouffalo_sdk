/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef NORFLASH_SFDP_DEF_H
#define NORFLASH_SFDP_DEF_H

#include <stdint.h>

/* x_y_z: command/address/data line counts; 3B/4B: address byte count.
 * Command availability, mode clocks and dummy clocks are device dependent.
 * Legacy 3B opcodes may also accept four address bytes in 4-byte mode.
 * Dedicated 4B opcodes require their own support indication in BFPT/4BAIT.
 */
#define NORFLASH_CMD_WRITE_ENABLE             (0x06U)
#define NORFLASH_CMD_WRITE_DISABLE            (0x04U)
#define NORFLASH_CMD_READ_JEDEC_ID            (0x9FU)
#define NORFLASH_CMD_READ_SFDP                (0x5AU)
#define NORFLASH_CMD_READ_STATUS_REG1         (0x05U)
#define NORFLASH_CMD_WRITE_STATUS_REG1        (0x01U)
#define NORFLASH_CMD_READ_1_1_1_3B            (0x03U)
#define NORFLASH_CMD_READ_1_1_1_4B            (0x13U)
#define NORFLASH_CMD_FAST_READ_1_1_1_3B       (0x0BU)
#define NORFLASH_CMD_FAST_READ_1_1_1_4B       (0x0CU)
#define NORFLASH_CMD_FAST_READ_1_1_2_3B       (0x3BU)
#define NORFLASH_CMD_FAST_READ_1_1_2_4B       (0x3CU)
#define NORFLASH_CMD_FAST_READ_1_2_2_3B       (0xBBU)
#define NORFLASH_CMD_FAST_READ_1_2_2_4B       (0xBCU)
#define NORFLASH_CMD_FAST_READ_1_1_4_3B       (0x6BU)
#define NORFLASH_CMD_FAST_READ_1_1_4_4B       (0x6CU)
#define NORFLASH_CMD_FAST_READ_1_4_4_3B       (0xEBU)
#define NORFLASH_CMD_FAST_READ_1_4_4_4B       (0xECU)
#define NORFLASH_CMD_PAGE_PROGRAM_1_1_1_3B    (0x02U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_1_1_4B    (0x12U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_1_4_3B    (0x32U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_1_4_4B    (0x34U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_4_4_3B    (0x38U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_4_4_4B    (0x3EU)
#define NORFLASH_CMD_ERASE_4K_3B              (0x20U)
#define NORFLASH_CMD_ERASE_32K_3B             (0x52U)
#define NORFLASH_CMD_ERASE_64K_3B             (0xD8U)
#define NORFLASH_CMD_ERASE_4K_4B              (0x21U)
#define NORFLASH_CMD_ERASE_32K_4B             (0x5CU)
#define NORFLASH_CMD_ERASE_64K_4B             (0xDCU)
#define NORFLASH_CMD_CHIP_ERASE               (0xC7U)
#define NORFLASH_CMD_CHIP_ERASE_ALT           (0x60U)
#define NORFLASH_CMD_ENTER_4BYTE_ADDRESS_MODE (0xB7U)
#define NORFLASH_CMD_EXIT_4BYTE_ADDRESS_MODE  (0xE9U)
#define NORFLASH_CMD_RESET_ENABLE             (0x66U)
#define NORFLASH_CMD_RESET                    (0x99U)
#define NORFLASH_CMD_DEEP_POWER_DOWN          (0xB9U)
#define NORFLASH_CMD_RELEASE_POWER_DOWN       (0xABU)

/* JESD216F.02 4.1/6.2.3: long-latency devices may require this command.
 * Select it by SFDP access protocol, not by BFPT/4BAIT capability bits.
 * FETCH has no address, dummy or data phase; it is not READ_SFDP.
 */
#define NORFLASH_CMD_FETCH_SFDP (0x5BU)

/* Optional command conventions. The opcode alone does not establish support.
 * Read Flag Status is advertised by BFPT DWORD14; suspend/resume opcodes must
 * be obtained from DWORD13. 75h/7Ah below are common values, not fixed by SFDP.
 * CLEAR_FLAG_STATUS_REG (50h) is a different device-specific operation from
 * VOLATILE_STATUS_WRITE_ENABLE (also 50h); select by the device command set.
 */
#define NORFLASH_CMD_READ_FLAG_STATUS_REG             (0x70U)
#define NORFLASH_CMD_CLEAR_FLAG_STATUS_REG            (0x50U)
#define NORFLASH_CMD_PROGRAM_ERASE_SUSPEND            (0x75U)
#define NORFLASH_CMD_PROGRAM_ERASE_RESUME             (0x7AU)
#define NORFLASH_CMD_DTR_READ_1S_1D_1D_3B             (0x0DU)
#define NORFLASH_CMD_DTR_READ_1S_2D_2D_3B             (0xBDU)
#define NORFLASH_CMD_DTR_READ_1S_4D_4D_3B             (0xEDU)
#define NORFLASH_CMD_DTR_READ_1S_1D_1D_4B             (0x0EU)
#define NORFLASH_CMD_DTR_READ_1S_2D_2D_4B             (0xBEU)
#define NORFLASH_CMD_DTR_READ_1S_4D_4D_4B             (0xEEU)
#define NORFLASH_CMD_READ_VOLATILE_SECTOR_LOCK_4B     (0xE0U)
#define NORFLASH_CMD_WRITE_VOLATILE_SECTOR_LOCK_4B    (0xE1U)
#define NORFLASH_CMD_READ_NONVOLATILE_SECTOR_LOCK_4B  (0xE2U)
#define NORFLASH_CMD_WRITE_NONVOLATILE_SECTOR_LOCK_4B (0xE3U)

/* Optional octal command conventions; fixed 4B values are defined by 4BAIT.
 * For 3B fast reads, BFPT DWORD17 supplies the actual device opcodes.
 */
#define NORFLASH_CMD_FAST_READ_1_1_8_3B    (0x8BU)
#define NORFLASH_CMD_FAST_READ_1_8_8_3B    (0xCBU)
#define NORFLASH_CMD_FAST_READ_1_1_8_4B    (0x7CU)
#define NORFLASH_CMD_FAST_READ_1_8_8_4B    (0xCCU)
#define NORFLASH_CMD_DTR_READ_1S_8D_8D_4B  (0xFDU)
#define NORFLASH_CMD_PAGE_PROGRAM_1_1_8_3B (0x82U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_8_8_3B (0xC2U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_1_8_4B (0x84U)
#define NORFLASH_CMD_PAGE_PROGRAM_1_8_8_4B (0x8EU)

/* BFPT DWORD15/16/19 mode-control methods; select only an advertised method.
 * Register payload lengths and write-enable requirements belong to that method.
 */
#define NORFLASH_CMD_ENTER_QPI                                 (0x38U)
#define NORFLASH_CMD_ENTER_QPI_ALT                             (0x35U)
#define NORFLASH_CMD_EXIT_QPI                                  (0xFFU)
#define NORFLASH_CMD_EXIT_QPI_ALT                              (0xF5U)
#define NORFLASH_CMD_RESET_ALT                                 (0xF0U)
#define NORFLASH_CMD_READ_EXTENDED_ADDRESS_REG                 (0xC8U)
#define NORFLASH_CMD_WRITE_EXTENDED_ADDRESS_REG                (0xC5U)
#define NORFLASH_CMD_READ_BANK_REG                             (0x16U)
#define NORFLASH_CMD_WRITE_BANK_REG                            (0x17U)
#define NORFLASH_CMD_READ_NONVOLATILE_CONFIGURATION_REG        (0xB5U)
#define NORFLASH_CMD_WRITE_NONVOLATILE_CONFIGURATION_REG       (0xB1U)
#define NORFLASH_CMD_READ_VOLATILE_CONFIGURATION_REG           (0x85U)
#define NORFLASH_CMD_WRITE_VOLATILE_CONFIGURATION_REG          (0x81U)
#define NORFLASH_CMD_READ_ENHANCED_VOLATILE_CONFIGURATION_REG  (0x65U)
#define NORFLASH_CMD_WRITE_ENHANCED_VOLATILE_CONFIGURATION_REG (0x61U)
#define NORFLASH_CMD_READ_ANY_REG_3B                           (0x65U)
#define NORFLASH_CMD_WRITE_ANY_REG_3B                          (0x71U)
#define NORFLASH_CMD_ENTER_OCTAL                               (0xE8U)
#define NORFLASH_CMD_WRITE_CONFIGURATION_REG2_4B               (0x72U)

/* Common alternatives; select the status-register layout for the device. */
#define NORFLASH_CMD_READ_STATUS_REG2             (0x35U)
#define NORFLASH_CMD_WRITE_STATUS_REG2            (0x31U)
#define NORFLASH_CMD_READ_STATUS_REG2_ALT         (0x3FU)
#define NORFLASH_CMD_WRITE_STATUS_REG2_ALT        (0x3EU)
#define NORFLASH_CMD_READ_STATUS_REG3             (0x15U)
#define NORFLASH_CMD_WRITE_STATUS_REG3            (0x11U)
#define NORFLASH_CMD_VOLATILE_STATUS_WRITE_ENABLE (0x50U)

#define NORFLASH_STATUS_BUSY (1U << 0)
#define NORFLASH_STATUS_WEL  (1U << 1)

#define NORFLASH_SFDP_SIGNATURE                      (0x50444653UL)
#define NORFLASH_SFDP_HEADER_ADDRESS                 (0x000000UL)
#define NORFLASH_SFDP_PARAMETER_HEADER_ADDRESS       (0x000008UL)
#define NORFLASH_SFDP_ADDRESS_BYTES                  (3U)
#define NORFLASH_SFDP_DUMMY_CLOCKS                   (8U)
#define NORFLASH_SFDP_ACCESS_PROTOCOL                (0xFFU)
#define NORFLASH_SFDP_MAJOR_REVISION                 (1U)
#define NORFLASH_SFDP_MINOR_JESD216                  (0U)
#define NORFLASH_SFDP_MINOR_JESD216A                 (5U)
#define NORFLASH_SFDP_MINOR_JESD216B                 (6U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216            (9U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216A           (16U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216B           (16U)
#define NORFLASH_SFDP_PARAMETER_ID_BFPT              (0xFF00U)
#define NORFLASH_SFDP_PARAMETER_ID_SECTOR_MAP        (0xFF81U)
#define NORFLASH_SFDP_PARAMETER_ID_4BYTE_INSTRUCTION (0xFF84U)

#define NORFLASH_SFDP_ADDRESS_3BYTE_ONLY                   (0U)
#define NORFLASH_SFDP_ADDRESS_3BYTE_OR_4BYTE               (1U)
#define NORFLASH_SFDP_ADDRESS_4BYTE_ONLY                   (2U)
#define NORFLASH_SFDP_QER_NONE                             (0U)
#define NORFLASH_SFDP_QER_SR2_BIT1_CLEAR_ON_1BYTE_WRITE    (1U)
#define NORFLASH_SFDP_QER_SR1_BIT6                         (2U)
#define NORFLASH_SFDP_QER_SR2_BIT7                         (3U)
#define NORFLASH_SFDP_QER_SR2_BIT1_PRESERVE_ON_1BYTE_WRITE (4U)
#define NORFLASH_SFDP_QER_SR2_BIT1                         (5U)

#define NORFLASH_SFDP_MINOR_JESD216C                        (7U)
#define NORFLASH_SFDP_MINOR_JESD216D                        (8U)
#define NORFLASH_SFDP_MINOR_JESD216E                        (9U)
#define NORFLASH_SFDP_MINOR_JESD216F                        (10U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216C                  (20U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216D                  (20U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216E                  (20U)
#define NORFLASH_SFDP_BFPT_DWORDS_JESD216F                  (23U)
#define NORFLASH_SFDP_BFPT_MINOR_REVISION_JESD216F          (8U)
#define NORFLASH_SFDP_XSPI_PROFILE1_MINOR_REVISION_JESD216F (1U)
#define NORFLASH_SFDP_XSPI_PROFILE1_DWORDS_JESD216F         (6U)
#define NORFLASH_SFDP_PARAMETER_ID_MSPT                     (0xFF8BU)
#define NORFLASH_SFDP_MAX_PARAMETER_DWORDS                  (255U)
#define NORFLASH_SFDP_MAX_PARAMETER_HEADERS                 (255U)
#define NORFLASH_SFDP_READ_SAFE_FREQUENCY_HZ                (50000000UL)
#define NORFLASH_SFDP_HEADER_SIZE                           (8U)
#define NORFLASH_SFDP_PARAMETER_HEADER_SIZE                 (8U)
#define NORFLASH_SFDP_PARAMETER_ID_RPMC                     (0xFF03U)
#define NORFLASH_SFDP_PARAMETER_ID_XSPI_PROFILE1            (0xFF05U)
#define NORFLASH_SFDP_PARAMETER_ID_XSPI_PROFILE2            (0xFF06U)
#define NORFLASH_SFDP_PARAMETER_ID_SCCR_MAP                 (0xFF87U)
#define NORFLASH_SFDP_PARAMETER_ID_SCCR_MAP_MULTICHIP       (0xFF88U)
#define NORFLASH_SFDP_PARAMETER_ID_SCCR_MAP_XSPI_PROFILE2   (0xFF09U)
#define NORFLASH_SFDP_PARAMETER_ID_OCTAL_DDR_SEQUENCE       (0xFF0AU)
#define NORFLASH_SFDP_PARAMETER_ID_QUAD_IO_WITH_DS          (0xFF0CU)
#define NORFLASH_SFDP_PARAMETER_ID_QUAD_DDR_SEQUENCE        (0xFF8DU)
#define NORFLASH_SFDP_PARAMETER_ID_SECURE_PACKET            (0xFF8EU)
#define NORFLASH_SFDP_QER_SR2_BIT1_WRITE_REG2               (6U)
#define NORFLASH_SFDP_COMMAND_EXTENSION_REPEAT              (0U)
#define NORFLASH_SFDP_COMMAND_EXTENSION_INVERT              (1U)
#define NORFLASH_SFDP_COMMAND_EXTENSION_16BIT               (3U)
#define NORFLASH_SFDP_SECTOR_MAP_DESCRIPTOR_COMMAND         (0U)
#define NORFLASH_SFDP_SECTOR_MAP_DESCRIPTOR_MAP             (1U)
#define NORFLASH_SFDP_SECTOR_MAP_ADDRESS_NONE               (0U)
#define NORFLASH_SFDP_SECTOR_MAP_ADDRESS_3B                 (1U)
#define NORFLASH_SFDP_SECTOR_MAP_ADDRESS_4B                 (2U)
#define NORFLASH_SFDP_SECTOR_MAP_ADDRESS_CURRENT            (3U)
#define NORFLASH_SFDP_SECTOR_MAP_DUMMY_CURRENT              (15U)
#define NORFLASH_SFDP_SECTOR_MAP_REGION_SIZE_UNIT           (256U)

/* Section 6.2.2: NPH=FFh is reserved, not a 256-header device. */
#define NORFLASH_SFDP_NPH_RESERVED (0xFFU)
/* Section 6.2.3: recognized access protocols; other values are reserved. */
#define NORFLASH_SFDP_ACCESS_XSPI_NAND_CLASS1             (0xF0U)
#define NORFLASH_SFDP_ACCESS_XSPI_NAND_CLASS2             (0xF1U)
#define NORFLASH_SFDP_ACCESS_SPI_NAND_CLASS1              (0xF4U)
#define NORFLASH_SFDP_ACCESS_SPI_NAND_CLASS2              (0xF5U)
#define NORFLASH_SFDP_ACCESS_XSPI_NOR_PROFILE2            (0xFAU)
#define NORFLASH_SFDP_ACCESS_XSPI_NOR_PROFILE1_3B         (0xFCU)
#define NORFLASH_SFDP_ACCESS_XSPI_NOR_PROFILE1_4B_DUMMY20 (0xFDU)
#define NORFLASH_SFDP_ACCESS_XSPI_NOR_PROFILE1_4B_DUMMY8  (0xFEU)

/* Wire data is little endian. These bitfields require a compiler ABI that
 * allocates uint32_t bitfields from bit 0 upward.
 * dwords[0] corresponds to dword1. Use aligned storage for these unions.
 * Encoded sizes, times and method fields retain their JESD216 encodings.
 * Layout reference: JESD216F.02, sections 6.4 through 6.16.
 * SFDP header revision and individual parameter-table revisions are separate.
 * BFPT is mandatory for SPI NOR; the other tables below are optional.
 * MSPT (FF8Bh) contents depend on the medium. NAND MSPT follows JESD230C
 * and is not a Basic Flash Parameter Table. Honor each header length
 * and revision, and skip unknown parameter IDs.
 * Source: ../JESD216F-02.pdf.
 */
typedef union norflash_sfdp_header {
    uint32_t dwords[2];

    struct {
        struct {
            uint32_t signature : 32;
        } dword1;
        struct {
            uint32_t minor_revision                   : 8;
            uint32_t major_revision                   : 8;
            uint32_t parameter_header_count_minus_one : 8;
            uint32_t access_protocol                  : 8;
        } dword2;
    };
} norflash_sfdp_header_t;

typedef union norflash_sfdp_parameter_header {
    uint32_t dwords[2];

    struct {
        struct {
            uint32_t parameter_id_lsb : 8;
            uint32_t minor_revision   : 8;
            uint32_t major_revision   : 8;
            uint32_t length_dwords    : 8;
        } dword1;
        struct {
            uint32_t table_pointer    : 24;
            uint32_t parameter_id_msb : 8;
        } dword2;
    };
} norflash_sfdp_parameter_header_t;

/* Basic Flash Parameter Table through JESD216F (DWORD1..23).
 * Read only the length advertised by its parameter header; the original
 * JESD216 table has 9 DWORDs, A/B have 16, C/D/E have 20, F has 23.
 * Do not read fields beyond the advertised length; do not copy a longer
 * table into this union without limiting the copy to its storage size.
 * Density: flag=0 -> density+1 bits; flag=1 -> 2^density bits.
 * Page/erase sizes are 2^exponent bytes; erase exponent 0 is unsupported.
 */
typedef union norflash_sfdp_bfpt {
    uint32_t dwords[23];

    struct {
        struct {
            uint32_t erase_4k_support                    : 2;
            uint32_t write_granularity                   : 1;
            uint32_t volatile_status_block_protect       : 1;
            uint32_t volatile_status_write_enable_opcode : 1;
            uint32_t reserved0                           : 3;
            uint32_t erase_4k_opcode                     : 8;
            uint32_t support_fast_read_1_1_2             : 1;
            uint32_t address_bytes                       : 2;
            uint32_t support_dtr                         : 1;
            uint32_t support_fast_read_1_2_2             : 1;
            uint32_t support_fast_read_1_4_4             : 1;
            uint32_t support_fast_read_1_1_4             : 1;
            uint32_t reserved1                           : 9;
        } dword1;
        struct {
            uint32_t density             : 31;
            uint32_t density_is_exponent : 1;
        } dword2;
        struct {
            uint32_t dummy_clocks_1_4_4 : 5;
            uint32_t mode_clocks_1_4_4  : 3;
            uint32_t opcode_1_4_4       : 8;
            uint32_t dummy_clocks_1_1_4 : 5;
            uint32_t mode_clocks_1_1_4  : 3;
            uint32_t opcode_1_1_4       : 8;
        } dword3;
        struct {
            uint32_t dummy_clocks_1_1_2 : 5;
            uint32_t mode_clocks_1_1_2  : 3;
            uint32_t opcode_1_1_2       : 8;
            uint32_t dummy_clocks_1_2_2 : 5;
            uint32_t mode_clocks_1_2_2  : 3;
            uint32_t opcode_1_2_2       : 8;
        } dword4;
        struct {
            uint32_t support_fast_read_2_2_2 : 1;
            uint32_t reserved0               : 3;
            uint32_t support_fast_read_4_4_4 : 1;
            uint32_t reserved1               : 27;
        } dword5;
        struct {
            uint32_t reserved0          : 16;
            uint32_t dummy_clocks_2_2_2 : 5;
            uint32_t mode_clocks_2_2_2  : 3;
            uint32_t opcode_2_2_2       : 8;
        } dword6;
        struct {
            uint32_t reserved0          : 16;
            uint32_t dummy_clocks_4_4_4 : 5;
            uint32_t mode_clocks_4_4_4  : 3;
            uint32_t opcode_4_4_4       : 8;
        } dword7;
        struct {
            uint32_t erase_type1_size_exponent : 8;
            uint32_t erase_type1_opcode        : 8;
            uint32_t erase_type2_size_exponent : 8;
            uint32_t erase_type2_opcode        : 8;
        } dword8;
        struct {
            uint32_t erase_type3_size_exponent : 8;
            uint32_t erase_type3_opcode        : 8;
            uint32_t erase_type4_size_exponent : 8;
            uint32_t erase_type4_opcode        : 8;
        } dword9;
        struct {
            uint32_t erase_time_multiplier  : 4;
            uint32_t erase_type1_time_count : 5;
            uint32_t erase_type1_time_unit  : 2;
            uint32_t erase_type2_time_count : 5;
            uint32_t erase_type2_time_unit  : 2;
            uint32_t erase_type3_time_count : 5;
            uint32_t erase_type3_time_unit  : 2;
            uint32_t erase_type4_time_count : 5;
            uint32_t erase_type4_time_unit  : 2;
        } dword10;
        struct {
            uint32_t program_time_multiplier            : 4;
            uint32_t page_size_exponent                 : 4;
            uint32_t page_program_time_count            : 5;
            uint32_t page_program_time_unit             : 1;
            uint32_t first_byte_program_time_count      : 4;
            uint32_t first_byte_program_time_unit       : 1;
            uint32_t additional_byte_program_time_count : 4;
            uint32_t additional_byte_program_time_unit  : 1;
            uint32_t chip_erase_time_count              : 5;
            uint32_t chip_erase_time_unit               : 2;
            uint32_t reserved0                          : 1;
        } dword11;
        struct {
            uint32_t program_suspend_prohibited_operations : 4;
            uint32_t erase_suspend_prohibited_operations   : 4;
            uint32_t reserved0                             : 1;
            uint32_t program_resume_to_suspend_interval    : 4;
            uint32_t program_suspend_latency_count         : 5;
            uint32_t program_suspend_latency_unit          : 2;
            uint32_t erase_resume_to_suspend_interval      : 4;
            uint32_t erase_suspend_latency_count           : 5;
            uint32_t erase_suspend_latency_unit            : 2;
            uint32_t suspend_resume_unsupported            : 1;
        } dword12;
        struct {
            uint32_t program_resume_opcode  : 8;
            uint32_t program_suspend_opcode : 8;
            uint32_t erase_resume_opcode    : 8;
            uint32_t erase_suspend_opcode   : 8;
        } dword13;
        struct {
            uint32_t reserved0                   : 2;
            uint32_t busy_polling_methods        : 6;
            uint32_t power_down_exit_time_count  : 5;
            uint32_t power_down_exit_time_unit   : 2;
            uint32_t power_down_exit_opcode      : 8;
            uint32_t power_down_enter_opcode     : 8;
            uint32_t deep_power_down_unsupported : 1;
        } dword14;
        struct {
            uint32_t mode_4_4_4_disable_sequence : 4;
            uint32_t mode_4_4_4_enable_sequence  : 5;
            uint32_t support_mode_0_4_4          : 1;
            uint32_t mode_0_4_4_exit_methods     : 6;
            uint32_t mode_0_4_4_entry_methods    : 4;
            uint32_t quad_enable_requirements    : 3;
            uint32_t hold_reset_disable          : 1;
            uint32_t reserved0                   : 8;
        } dword15;
        struct {
            uint32_t status_register_write_enable_methods : 7;
            uint32_t reserved0                            : 1;
            uint32_t soft_reset_rescue_methods            : 6;
            uint32_t exit_4byte_address_methods           : 10;
            uint32_t enter_4byte_address_methods          : 8;
        } dword16;
        struct {
            uint32_t dummy_clocks_1_8_8 : 5;
            uint32_t mode_clocks_1_8_8  : 3;
            uint32_t opcode_1_8_8       : 8;
            uint32_t dummy_clocks_1_1_8 : 5;
            uint32_t mode_clocks_1_1_8  : 3;
            uint32_t opcode_1_1_8       : 8;
        } dword17;
        struct {
            uint32_t reserved0                      : 18;
            uint32_t output_driver_strength_support : 5;
            uint32_t jedec_protocol_reset           : 1;
            uint32_t str_data_strobe_waveform       : 2;
            uint32_t support_data_strobe_4s_4s_4s   : 1;
            uint32_t support_data_strobe_4s_4d_4d   : 1;
            uint32_t reserved1                      : 1;
            uint32_t octal_dtr_command_extension    : 2;
            uint32_t octal_dtr_byte_order_swapped   : 1;
        } dword18;
        struct {
            uint32_t mode_8_8_8_disable_sequence : 4;
            uint32_t mode_8_8_8_enable_sequence  : 5;
            uint32_t support_mode_0_8_8          : 1;
            uint32_t mode_0_8_8_exit_methods     : 6;
            uint32_t mode_0_8_8_entry_methods    : 4;
            uint32_t octal_enable_requirements   : 3;
            uint32_t reserved0                   : 9;
        } dword19;
        struct {
            uint32_t max_speed_4s_4s_4s_without_ds : 4;
            uint32_t max_speed_4s_4s_4s_with_ds    : 4;
            uint32_t max_speed_4s_4d_4d_without_ds : 4;
            uint32_t max_speed_4s_4d_4d_with_ds    : 4;
            uint32_t max_speed_8s_8s_8s_without_ds : 4;
            uint32_t max_speed_8s_8s_8s_with_ds    : 4;
            uint32_t max_speed_8d_8d_8d_without_ds : 4;
            uint32_t max_speed_8d_8d_8d_with_ds    : 4;
        } dword20;
        struct {
            uint32_t support_fast_read_1s_1d_1d : 1;
            uint32_t support_fast_read_1s_2d_2d : 1;
            uint32_t support_fast_read_1s_4d_4d : 1;
            uint32_t support_fast_read_4s_4d_4d : 1;
            uint32_t reserved0                  : 28;
        } dword21;
        struct {
            uint32_t dummy_clocks_1s_1d_1d : 5;
            uint32_t mode_clocks_1s_1d_1d  : 3;
            uint32_t opcode_1s_1d_1d       : 8;
            uint32_t dummy_clocks_1s_2d_2d : 5;
            uint32_t mode_clocks_1s_2d_2d  : 3;
            uint32_t opcode_1s_2d_2d       : 8;
        } dword22;
        struct {
            uint32_t dummy_clocks_1s_4d_4d : 5;
            uint32_t mode_clocks_1s_4d_4d  : 3;
            uint32_t opcode_1s_4d_4d       : 8;
            uint32_t dummy_clocks_4s_4d_4d : 5;
            uint32_t mode_clocks_4s_4d_4d  : 3;
            uint32_t opcode_4s_4d_4d       : 8;
        } dword23;
    };
} norflash_sfdp_bfpt_t;

/* 4-Byte Address Instruction Table: support flags and erase opcodes. */
typedef union norflash_sfdp_4byte_instruction_table {
    uint32_t dwords[2];

    struct {
        struct {
            uint32_t support_read_1_1_1                    : 1;
            uint32_t support_fast_read_1_1_1               : 1;
            uint32_t support_fast_read_1_1_2               : 1;
            uint32_t support_fast_read_1_2_2               : 1;
            uint32_t support_fast_read_1_1_4               : 1;
            uint32_t support_fast_read_1_4_4               : 1;
            uint32_t support_page_program_1_1_1            : 1;
            uint32_t support_page_program_1_1_4            : 1;
            uint32_t support_page_program_1_4_4            : 1;
            uint32_t support_erase_type1                   : 1;
            uint32_t support_erase_type2                   : 1;
            uint32_t support_erase_type3                   : 1;
            uint32_t support_erase_type4                   : 1;
            uint32_t support_dtr_read_1_1_1                : 1;
            uint32_t support_dtr_read_1_2_2                : 1;
            uint32_t support_dtr_read_1_4_4                : 1;
            uint32_t support_volatile_sector_lock_read     : 1;
            uint32_t support_volatile_sector_lock_write    : 1;
            uint32_t support_nonvolatile_sector_lock_read  : 1;
            uint32_t support_nonvolatile_sector_lock_write : 1;
            uint32_t support_fast_read_1_1_8               : 1;
            uint32_t support_fast_read_1_8_8               : 1;
            uint32_t support_dtr_read_1_8_8                : 1;
            uint32_t support_page_program_1_1_8            : 1;
            uint32_t support_page_program_1_8_8            : 1;
            uint32_t reserved0                             : 7;
        } dword1;
        struct {
            uint32_t erase_type1_opcode : 8;
            uint32_t erase_type2_opcode : 8;
            uint32_t erase_type3_opcode : 8;
            uint32_t erase_type4_opcode : 8;
        } dword2;
    };
} norflash_sfdp_4byte_instruction_table_t;

/* Sector Map (FF81h) is a variable-length stream: optional two-DWORD
 * detection commands, then map headers followed by their region DWORDs.
 * region_count_minus_one + 1 DWORDs follow each map header.
 */
/* JESD216F 6.5.3/6.5.4: configuration detection command. */
typedef union norflash_sfdp_sector_map_command {
    uint32_t dwords[2];

    struct {
        struct {
            uint32_t sequence_end    : 1;
            uint32_t descriptor_type : 1;
            uint32_t reserved0       : 6;
            uint32_t opcode          : 8;
            uint32_t dummy_clocks    : 4;
            uint32_t reserved1       : 2;
            uint32_t address_length  : 2;
            uint32_t read_data_mask  : 8;
        } dword1;
        struct {
            uint32_t address : 32;
        } dword2;
    };
} norflash_sfdp_sector_map_command_t;

/* JESD216F 6.5.5: one header per configuration map. */
typedef union norflash_sfdp_sector_map_header {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t sequence_end           : 1;
            uint32_t descriptor_type        : 1;
            uint32_t reserved0              : 6;
            uint32_t configuration_id       : 8;
            uint32_t region_count_minus_one : 8;
            uint32_t reserved1              : 8;
        } dword1;
    };
} norflash_sfdp_sector_map_header_t;

/* JESD216F 6.5.6: region size = (value + 1) * 256 bytes. */
typedef union norflash_sfdp_sector_map_region {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t support_erase_type1     : 1;
            uint32_t support_erase_type2     : 1;
            uint32_t support_erase_type3     : 1;
            uint32_t support_erase_type4     : 1;
            uint32_t reserved0               : 4;
            uint32_t size_256bytes_minus_one : 24;
        } dword1;
    };
} norflash_sfdp_sector_map_region_t;

/* JESD216F 6.6: RPMC properties; opcodes come from this table. */
typedef union norflash_sfdp_rpmc {
    uint32_t dwords[2];

    struct {
        struct {
            uint32_t flash_hardening_unsupported : 1;
            uint32_t counter_size                : 1;
            uint32_t busy_polling_method         : 1;
            uint32_t reserved0                   : 1;
            uint32_t counter_count_minus_one     : 4;
            uint32_t write_packet_opcode         : 8;
            uint32_t read_packet_opcode          : 8;
            uint32_t update_rate_exponent        : 4;
            uint32_t reserved1                   : 4;
        } dword1;
        struct {
            uint32_t read_poll_delay_count   : 5;
            uint32_t read_poll_delay_unit    : 2;
            uint32_t reserved0               : 1;
            uint32_t write_short_delay_count : 5;
            uint32_t write_short_delay_unit  : 2;
            uint32_t reserved1               : 1;
            uint32_t write_long_delay_count  : 5;
            uint32_t write_long_delay_unit   : 2;
            uint32_t reserved2               : 9;
        } dword2;
    };
} norflash_sfdp_rpmc_t;

/* JESD216F 6.13/6.15: FF0Ah octal / FF8Dh quad DDR entry sequences.
 * Each length is 0..7; bytes are sent byte1 first, not in memory order.
 * Each nonempty sequence is a separate chip-select transaction. */
typedef union norflash_sfdp_ddr_mode_sequence {
    uint32_t dwords[8];

    struct {
        struct {
            uint32_t sequence1_byte3  : 8;
            uint32_t sequence1_byte2  : 8;
            uint32_t sequence1_byte1  : 8;
            uint32_t sequence1_length : 8;
        } dword1;
        struct {
            uint32_t sequence1_byte7 : 8;
            uint32_t sequence1_byte6 : 8;
            uint32_t sequence1_byte5 : 8;
            uint32_t sequence1_byte4 : 8;
        } dword2;
        struct {
            uint32_t sequence2_byte3  : 8;
            uint32_t sequence2_byte2  : 8;
            uint32_t sequence2_byte1  : 8;
            uint32_t sequence2_length : 8;
        } dword3;
        struct {
            uint32_t sequence2_byte7 : 8;
            uint32_t sequence2_byte6 : 8;
            uint32_t sequence2_byte5 : 8;
            uint32_t sequence2_byte4 : 8;
        } dword4;
        struct {
            uint32_t sequence3_byte3  : 8;
            uint32_t sequence3_byte2  : 8;
            uint32_t sequence3_byte1  : 8;
            uint32_t sequence3_length : 8;
        } dword5;
        struct {
            uint32_t sequence3_byte7 : 8;
            uint32_t sequence3_byte6 : 8;
            uint32_t sequence3_byte5 : 8;
            uint32_t sequence3_byte4 : 8;
        } dword6;
        struct {
            uint32_t sequence4_byte3  : 8;
            uint32_t sequence4_byte2  : 8;
            uint32_t sequence4_byte1  : 8;
            uint32_t sequence4_length : 8;
        } dword7;
        struct {
            uint32_t sequence4_byte7 : 8;
            uint32_t sequence4_byte6 : 8;
            uint32_t sequence4_byte5 : 8;
            uint32_t sequence4_byte4 : 8;
        } dword8;
    };
} norflash_sfdp_ddr_mode_sequence_t;

/* SCCR single-bit entry layout (6.10): bit29 is role dependent.
 * It is sharing for program/erase errors, OTP for nonvolatile octal enables,
 * and reserved for WIP/QPI/STR-DTR selection/power-down status.
 * WEL uses a separate type because bit29 selects its write operation.
 * If addressed_access=0, bits23:20 are mode flags (4S,4D,8S,8D),
 * bits19:16 are dummy clocks; otherwise bits23:16 are the local address. */
typedef union norflash_sfdp_sccr_bit {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t write_opcode                       : 8;
            uint32_t read_opcode                        : 8;
            uint32_t local_address_or_direct_parameters : 8;
            uint32_t bit_location                       : 3;
            uint32_t local_address_in_byte1             : 1;
            uint32_t addressed_access                   : 1;
            uint32_t otp_or_shared_or_reserved          : 1;
            uint32_t polarity                           : 1;
            uint32_t supported                          : 1;
        } dword1;
    };
} norflash_sfdp_sccr_bit_t;

/* JESD216F.02 6.10.8: SCCR DWORD6, WEL write-access description.
 * bit29=0: write uses a register bit field; bit29=1: write directly sets WEL.
 * This is independent of bit28, which selects addressed versus direct access.
 */
typedef union norflash_sfdp_sccr_wel {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t write_opcode                       : 8;
            uint32_t read_opcode                        : 8;
            uint32_t local_address_or_direct_parameters : 8;
            uint32_t bit_location                       : 3;
            uint32_t local_address_in_byte1             : 1;
            uint32_t addressed_access                   : 1;
            uint32_t write_is_direct_operation          : 1;
            uint32_t polarity                           : 1;
            uint32_t supported                          : 1;
        } dword1;
    };
} norflash_sfdp_sccr_wel_t;

/* SCCR variable dummy-cycle control entry: 2/3/4/5 physical bits. */
typedef union norflash_sfdp_sccr_dummy_control {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t write_opcode                       : 8;
            uint32_t read_opcode                        : 8;
            uint32_t local_address_or_direct_parameters : 8;
            uint32_t bit_location                       : 3;
            uint32_t local_address_in_byte1             : 1;
            uint32_t addressed_access                   : 1;
            uint32_t bit_count_encoding                 : 2;
            uint32_t supported                          : 1;
        } dword1;
    };
} norflash_sfdp_sccr_dummy_control_t;

/* SCCR output-driver control entry: 0=unavailable, 1..3 physical bits. */
typedef union norflash_sfdp_sccr_driver_control {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t write_opcode                       : 8;
            uint32_t read_opcode                        : 8;
            uint32_t local_address_or_direct_parameters : 8;
            uint32_t bit_location                       : 3;
            uint32_t local_address_in_byte1             : 1;
            uint32_t addressed_access                   : 1;
            uint32_t reserved0                          : 1;
            uint32_t bit_count                          : 2;
        } dword1;
    };
} norflash_sfdp_sccr_driver_control_t;

/* SCCR generic addressed register access layout, volatile / nonvolatile. */
typedef union norflash_sfdp_sccr_register_access {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t dummy_clocks_1s_1s_1s         : 4;
            uint32_t reserved0                     : 2;
            uint32_t dummy_clocks_8d_8d_8d         : 4;
            uint32_t dummy_clocks_8s_8s_8s         : 4;
            uint32_t dummy_clocks_4s_4d_4d         : 4;
            uint32_t dummy_clocks_4s_4s_4s         : 4;
            uint32_t dummy_clocks_2s_2s_2s         : 4;
            uint32_t dummy_bytes_1s_1s_1s_encoding : 2;
            uint32_t address_bytes_minus_one       : 2;
            uint32_t write_supported               : 1;
            uint32_t read_supported                : 1;
        } dword1;
    };
} norflash_sfdp_sccr_register_access_t;

/* SCCR dummy-cycle patterns for 22..30 clocks. */
typedef union norflash_sfdp_sccr_dummy_patterns_30_22 {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0         : 2;
            uint32_t dummy22_pattern   : 5;
            uint32_t dummy22_supported : 1;
            uint32_t dummy24_pattern   : 5;
            uint32_t dummy24_supported : 1;
            uint32_t dummy26_pattern   : 5;
            uint32_t dummy26_supported : 1;
            uint32_t dummy28_pattern   : 5;
            uint32_t dummy28_supported : 1;
            uint32_t dummy30_pattern   : 5;
            uint32_t dummy30_supported : 1;
        } dword1;
    };
} norflash_sfdp_sccr_dummy_patterns_30_22_t;

/* SCCR dummy-cycle patterns for 12..20 clocks. */
typedef union norflash_sfdp_sccr_dummy_patterns_20_12 {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0         : 2;
            uint32_t dummy12_pattern   : 5;
            uint32_t dummy12_supported : 1;
            uint32_t dummy14_pattern   : 5;
            uint32_t dummy14_supported : 1;
            uint32_t dummy16_pattern   : 5;
            uint32_t dummy16_supported : 1;
            uint32_t dummy18_pattern   : 5;
            uint32_t dummy18_supported : 1;
            uint32_t dummy20_pattern   : 5;
            uint32_t dummy20_supported : 1;
        } dword1;
    };
} norflash_sfdp_sccr_dummy_patterns_20_12_t;

/* SCCR dummy-cycle patterns for 2..10 clocks. */
typedef union norflash_sfdp_sccr_dummy_patterns_10_2 {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0         : 2;
            uint32_t dummy2_pattern    : 5;
            uint32_t dummy2_supported  : 1;
            uint32_t dummy4_pattern    : 5;
            uint32_t dummy4_supported  : 1;
            uint32_t dummy6_pattern    : 5;
            uint32_t dummy6_supported  : 1;
            uint32_t dummy8_pattern    : 5;
            uint32_t dummy8_supported  : 1;
            uint32_t dummy10_pattern   : 5;
            uint32_t dummy10_supported : 1;
        } dword1;
    };
} norflash_sfdp_sccr_dummy_patterns_10_2_t;

/* JESD216F.02 6.10.30: SCCR DWORD28 output-driver bit patterns. */
typedef union norflash_sfdp_sccr_driver_patterns {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0            : 17;
            uint32_t driver_type4_pattern : 3;
            uint32_t driver_type3_pattern : 3;
            uint32_t driver_type2_pattern : 3;
            uint32_t driver_type1_pattern : 3;
            uint32_t driver_type0_pattern : 3;
        } dword1;
    };
} norflash_sfdp_sccr_driver_patterns_t;

/* FF87h: full SCCR map. Named entries correspond to DWORD1..28 in order.
 * A device may advertise a shorter map; do not access missing entries.
 */
typedef union norflash_sfdp_sccr_map {
    uint32_t dwords[28];

    struct {
        struct {
            uint32_t volatile_register_base : 32;
        } dword1;
        struct {
            uint32_t nonvolatile_register_base : 32;
        } dword2;
        norflash_sfdp_sccr_register_access_t volatile_register_access;
        norflash_sfdp_sccr_register_access_t nonvolatile_register_access;
        norflash_sfdp_sccr_bit_t wip;
        norflash_sfdp_sccr_wel_t wel;
        norflash_sfdp_sccr_bit_t program_error;
        norflash_sfdp_sccr_bit_t erase_error;
        norflash_sfdp_sccr_dummy_control_t volatile_dummy_control;
        norflash_sfdp_sccr_dummy_control_t nonvolatile_dummy_control;
        norflash_sfdp_sccr_dummy_patterns_30_22_t dummy_patterns_30_22;
        norflash_sfdp_sccr_dummy_patterns_20_12_t dummy_patterns_20_12;
        norflash_sfdp_sccr_dummy_patterns_10_2_t dummy_patterns_10_2;
        norflash_sfdp_sccr_bit_t volatile_qpi_enable;
        norflash_sfdp_sccr_bit_t nonvolatile_qpi_enable;
        norflash_sfdp_sccr_bit_t volatile_octal_enable;
        norflash_sfdp_sccr_bit_t nonvolatile_octal_enable;
        norflash_sfdp_sccr_bit_t volatile_str_dtr_select;
        norflash_sfdp_sccr_bit_t nonvolatile_str_dtr_select;
        norflash_sfdp_sccr_bit_t volatile_str_octal_enable;
        norflash_sfdp_sccr_bit_t nonvolatile_str_octal_enable;
        norflash_sfdp_sccr_bit_t volatile_dtr_octal_enable;
        norflash_sfdp_sccr_bit_t nonvolatile_dtr_octal_enable;
        norflash_sfdp_sccr_bit_t deep_power_down_status;
        norflash_sfdp_sccr_bit_t ultra_deep_power_down_status;
        norflash_sfdp_sccr_driver_control_t volatile_driver_control;
        norflash_sfdp_sccr_driver_control_t nonvolatile_driver_control;
        norflash_sfdp_sccr_driver_patterns_t driver_patterns;
    };
} norflash_sfdp_sccr_map_t;

/* FF88h: repeated pairs for die1, die2, ...; die0 bases are in FF87h.
 * The parameter-header length divided by two gives the number of extra dies. */
typedef union norflash_sfdp_sccr_die_offsets {
    uint32_t dwords[2];

    struct {
        struct {
            uint32_t volatile_register_base : 32;
        } dword1;
        struct {
            uint32_t nonvolatile_register_base : 32;
        } dword2;
    };
} norflash_sfdp_sccr_die_offsets_t;

/* FF0Ch: JESD251-1 x4 Quad I/O with Data Strobe, 4S-4D-4D.
 * Section 6.14.5 does not assign DWORD3 bits; keep its encoded value.
 * Interpret that field only with the applicable JESD251-1 definition. */
typedef union norflash_sfdp_quad_io_with_ds {
    uint32_t dwords[5];

    struct {
        struct {
            uint32_t wrapped_read_opcode                 : 8;
            uint32_t fast_read_opcode                    : 8;
            uint32_t reserved0                           : 6;
            uint32_t write_register_two_data_bytes       : 1;
            uint32_t write_register_four_modifier_bytes  : 1;
            uint32_t write_status_four_modifier_bytes    : 1;
            uint32_t read_nonvolatile_register_latency_8 : 1;
            uint32_t read_volatile_register_latency_8    : 1;
            uint32_t read_register_four_modifier_bytes   : 1;
            uint32_t read_status_latency_8               : 1;
            uint32_t read_status_four_modifier_bytes     : 1;
            uint32_t sfdp_dummy_20                       : 1;
            uint32_t sfdp_address_24bit_left_adjusted    : 1;
        } dword1;
        struct {
            uint32_t write_nonvolatile_register_opcode : 8;
            uint32_t write_volatile_register_opcode    : 8;
            uint32_t read_nonvolatile_register_opcode  : 8;
            uint32_t read_volatile_register_opcode     : 8;
        } dword2;
        struct {
            uint32_t optional_command_support : 32;
        } dword3;
        struct {
            uint32_t reserved0            : 2;
            uint32_t dummy_200mhz_pattern : 5;
            uint32_t dummy_200mhz_clocks  : 5;
            uint32_t reserved1            : 20;
        } dword4;
        struct {
            uint32_t reserved0            : 2;
            uint32_t dummy_100mhz_pattern : 5;
            uint32_t dummy_100mhz_clocks  : 5;
            uint32_t dummy_133mhz_pattern : 5;
            uint32_t dummy_133mhz_clocks  : 5;
            uint32_t dummy_166mhz_pattern : 5;
            uint32_t dummy_166mhz_clocks  : 5;
        } dword5;
    };
} norflash_sfdp_quad_io_with_ds_t;

/* FF05h: xSPI Profile 1.0. DWORD6 was added in JESD216F. */
typedef union norflash_sfdp_xspi_profile1 {
    uint32_t dwords[6];

    struct {
        struct {
            uint32_t wrapped_read_opcode                 : 8;
            uint32_t fast_read_opcode                    : 8;
            uint32_t reserved0                           : 6;
            uint32_t write_register_two_data_bytes       : 1;
            uint32_t write_register_four_modifier_bytes  : 1;
            uint32_t write_status_four_modifier_bytes    : 1;
            uint32_t read_nonvolatile_register_latency_8 : 1;
            uint32_t read_volatile_register_latency_8    : 1;
            uint32_t read_register_four_modifier_bytes   : 1;
            uint32_t read_status_latency_8               : 1;
            uint32_t read_status_four_modifier_bytes     : 1;
            uint32_t sfdp_dummy_20                       : 1;
            uint32_t sfdp_address_24bit_left_adjusted    : 1;
        } dword1;
        struct {
            uint32_t write_nonvolatile_register_opcode : 8;
            uint32_t write_volatile_register_opcode    : 8;
            uint32_t read_nonvolatile_register_opcode  : 8;
            uint32_t read_volatile_register_opcode     : 8;
        } dword2;
        struct {
            uint32_t reserved0                          : 10;
            uint32_t support_enter_default_protocol     : 1;
            uint32_t support_reset_default_protocol     : 1;
            uint32_t support_reset_enable               : 1;
            uint32_t support_soft_reset                 : 1;
            uint32_t support_exit_deep_power_down       : 1;
            uint32_t support_enter_deep_power_down      : 1;
            uint32_t support_write_nonvolatile_register : 1;
            uint32_t support_write_volatile_register    : 1;
            uint32_t support_write_register             : 1;
            uint32_t support_clear_flag_status          : 1;
            uint32_t support_write_status_configuration : 1;
            uint32_t support_read_nonvolatile_register  : 1;
            uint32_t support_read_volatile_register     : 1;
            uint32_t support_read_register              : 1;
            uint32_t support_read_flag_status           : 1;
            uint32_t support_read_configuration         : 1;
            uint32_t support_chip_erase                 : 1;
            uint32_t support_erase_32k                  : 1;
            uint32_t support_erase_4k                   : 1;
            uint32_t support_setup_read_wrap            : 1;
            uint32_t support_wrapped_read               : 1;
            uint32_t support_read_sfdp                  : 1;
        } dword3;
        struct {
            uint32_t reserved0            : 2;
            uint32_t dummy_200mhz_pattern : 5;
            uint32_t dummy_200mhz_clocks  : 5;
            uint32_t reserved1            : 20;
        } dword4;
        struct {
            uint32_t reserved0            : 2;
            uint32_t dummy_100mhz_pattern : 5;
            uint32_t dummy_100mhz_clocks  : 5;
            uint32_t dummy_133mhz_pattern : 5;
            uint32_t dummy_133mhz_clocks  : 5;
            uint32_t dummy_166mhz_pattern : 5;
            uint32_t dummy_166mhz_clocks  : 5;
        } dword5;
        struct {
            uint32_t default_dummy_8d_8d_8d : 5;
            uint32_t default_dummy_8s_8s_8s : 5;
            uint32_t reserved0              : 22;
        } dword6;
    };
} norflash_sfdp_xspi_profile1_t;

/* FF8Eh: secure packet properties and discovered read/write opcodes. */
typedef union norflash_sfdp_secure_packet {
    uint32_t dwords[4];

    struct {
        struct {
            uint32_t packet_structures           : 8;
            uint32_t reserved0                   : 16;
            uint32_t packet_buffer_size_encoding : 4;
            uint32_t modifier_size_encoding      : 2;
            uint32_t read_latency_source         : 2;
        } dword1;
        struct {
            uint32_t write_sdr_x2_opcode : 8;
            uint32_t read_sdr_x2_opcode  : 8;
            uint32_t write_sdr_x1_opcode : 8;
            uint32_t read_sdr_x1_opcode  : 8;
        } dword2;
        struct {
            uint32_t write_sdr_x8_opcode : 8;
            uint32_t read_sdr_x8_opcode  : 8;
            uint32_t write_sdr_x4_opcode : 8;
            uint32_t read_sdr_x4_opcode  : 8;
        } dword3;
        struct {
            uint32_t write_ddr_x8_opcode : 8;
            uint32_t read_ddr_x8_opcode  : 8;
            uint32_t write_ddr_x4_opcode : 8;
            uint32_t read_ddr_x4_opcode  : 8;
        } dword4;
    };
} norflash_sfdp_secure_packet_t;

/* FF06h: xSPI Profile 2.0 optional commands and frequency timings.
 * DWORD1 bit24 follows the Memory Wrapped label in section 6.9.3. */
typedef union norflash_sfdp_xspi_profile2 {
    uint32_t dwords[3];

    struct {
        struct {
            uint32_t reserved0                      : 5;
            uint32_t support_enter_spi              : 1;
            uint32_t support_program_resume         : 1;
            uint32_t support_program_suspend        : 1;
            uint32_t support_program_write_buffer   : 1;
            uint32_t support_write_to_buffer        : 1;
            uint32_t support_erase_resume           : 1;
            uint32_t support_erase_suspend          : 1;
            uint32_t support_chip_erase             : 1;
            uint32_t support_sector_erase           : 1;
            uint32_t support_word_program           : 1;
            uint32_t support_deep_power_down        : 1;
            uint32_t support_load_configuration     : 1;
            uint32_t support_read_configuration     : 1;
            uint32_t support_clear_status           : 1;
            uint32_t support_read_status            : 1;
            uint32_t support_status_register_enable : 1;
            uint32_t support_write_enable2          : 1;
            uint32_t support_write_enable1          : 1;
            uint32_t support_write_memory_wrapped   : 1;
            uint32_t support_memory_wrapped         : 1;
            uint32_t support_write_register_linear  : 1;
            uint32_t support_write_register_wrapped : 1;
            uint32_t support_read_memory_linear     : 1;
            uint32_t support_read_memory_wrapped    : 1;
            uint32_t support_read_register_linear   : 1;
            uint32_t support_read_register_wrapped  : 1;
            uint32_t support_xspi_profile2          : 1;
        } dword1;
        struct {
            uint32_t reserved0            : 2;
            uint32_t dummy_200mhz_pattern : 5;
            uint32_t dummy_200mhz_clocks  : 5;
            uint32_t reserved1            : 20;
        } dword2;
        struct {
            uint32_t reserved0            : 2;
            uint32_t dummy_100mhz_pattern : 5;
            uint32_t dummy_100mhz_clocks  : 5;
            uint32_t dummy_133mhz_pattern : 5;
            uint32_t dummy_133mhz_clocks  : 5;
            uint32_t dummy_166mhz_pattern : 5;
            uint32_t dummy_166mhz_clocks  : 5;
        } dword3;
    };
} norflash_sfdp_xspi_profile2_t;

/* Profile 2.0 program/erase error entry; 48-bit command-address framing. */
typedef union norflash_sfdp_xspi_profile2_sccr_error {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0              : 16;
            uint32_t local_address          : 8;
            uint32_t bit_location           : 4;
            uint32_t shared                 : 1;
            uint32_t local_address_in_byte1 : 1;
            uint32_t polarity               : 1;
            uint32_t supported              : 1;
        } dword1;
    };
} norflash_sfdp_xspi_profile2_sccr_error_t;

/* Profile 2.0 volatile/nonvolatile dummy-cycle control entry. */
typedef union norflash_sfdp_xspi_profile2_sccr_dummy_control {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0              : 15;
            uint32_t local_address          : 8;
            uint32_t lsb_location           : 4;
            uint32_t bit_count_encoding     : 2;
            uint32_t local_address_in_byte1 : 1;
            uint32_t reserved1              : 1;
            uint32_t supported              : 1;
        } dword1;
    };
} norflash_sfdp_xspi_profile2_sccr_dummy_control_t;

/* Profile 2.0 output-driver control locates its most significant bit. */
typedef union norflash_sfdp_xspi_profile2_sccr_driver_control {
    uint32_t dwords[1];

    struct {
        struct {
            uint32_t reserved0              : 17;
            uint32_t local_address          : 8;
            uint32_t msb_location           : 4;
            uint32_t local_address_in_byte1 : 1;
            uint32_t bit_count              : 2;
        } dword1;
    };
} norflash_sfdp_xspi_profile2_sccr_driver_control_t;

/* FF09h: complete xSPI Profile 2.0 SCCR map (13 DWORDs). */
typedef union norflash_sfdp_xspi_profile2_sccr_map {
    uint32_t dwords[13];

    struct {
        struct {
            uint32_t volatile_register_base : 32;
        } dword1;
        struct {
            uint32_t nonvolatile_register_base : 32;
        } dword2;
        struct {
            uint32_t reserved0                       : 3;
            uint32_t wip_local_address               : 8;
            uint32_t wip_bit_location                : 4;
            uint32_t wip_local_address_in_byte1      : 1;
            uint32_t wip_polarity                    : 1;
            uint32_t wip_supported                   : 1;
            uint32_t nonvolatile_dummy_clocks        : 5;
            uint32_t volatile_dummy_clocks           : 5;
            uint32_t command_address_length_encoding : 2;
            uint32_t write_supported                 : 1;
            uint32_t read_supported                  : 1;
        } dword3;
        norflash_sfdp_xspi_profile2_sccr_error_t program_error;
        norflash_sfdp_xspi_profile2_sccr_error_t erase_error;
        norflash_sfdp_xspi_profile2_sccr_dummy_control_t volatile_dummy_control;
        norflash_sfdp_xspi_profile2_sccr_dummy_control_t nonvolatile_dummy_control;
        norflash_sfdp_sccr_dummy_patterns_30_22_t dummy_patterns_30_22;
        norflash_sfdp_sccr_dummy_patterns_20_12_t dummy_patterns_20_12;
        norflash_sfdp_sccr_dummy_patterns_10_2_t dummy_patterns_10_2;
        norflash_sfdp_xspi_profile2_sccr_driver_control_t volatile_driver_control;
        norflash_sfdp_xspi_profile2_sccr_driver_control_t nonvolatile_driver_control;
        norflash_sfdp_sccr_driver_patterns_t driver_patterns;
    };
} norflash_sfdp_xspi_profile2_sccr_map_t;

#endif /* NORFLASH_SFDP_DEF_H */

/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "chry_nandflash.h"
#include "nandflash_def.h"

#define CHRY_NANDFLASH_PROBE_HZ       (10000000U)
#define CHRY_NANDFLASH_RESET_US       (500U)
#define CHRY_NANDFLASH_READY_US       (1000U)
#define CHRY_NANDFLASH_TIMEOUT_MARGIN (1000U)

/* B0h bit 6 selects OTP access on all devices in nand_chip_param[]. */
#define CHRY_NANDFLASH_OTP_ENABLE (1U << 6)

static int chry_nandflash_transfer(chry_nandflash_t *nandflash, uint8_t cmd,
                                   uint32_t address, uint8_t address_bytes, uint8_t address_lines,
                                   uint8_t dummy_bytes, uint8_t data_lines,
                                   const uint8_t *tx_buf, uint8_t *rx_buf, uint32_t len)
{
    struct chry_spi_request req;

    memset(&req, 0, sizeof(req));
    req.cs_pin = nandflash->cs_pin;
    req.freq = nandflash->freq;
    req.cmd_phase.cmd = cmd;
    req.cmd_phase.cmd_mode = CHRY_SPI_CMDMODE_1LINES;
    req.addr_phase.addr = address;
    req.addr_phase.addr_mode = address_bytes ? address_lines : CHRY_SPI_ADDRMODE_NONE;
    req.addr_phase.addr_size = address_bytes;
    req.dummy_phase.dummy_bytes = dummy_bytes;
    req.data_phase.direction = rx_buf ? CHRY_SPI_DATA_READ : CHRY_SPI_DATA_WRITE;
    req.data_phase.data_mode = len ? data_lines : CHRY_SPI_DATAMODE_NONE;

    /* The transport shares a pointer field for input and output buffers.
     * A DATA_WRITE host implementation must not modify the input buffer.
     */
    req.data_phase.buf = rx_buf ? rx_buf : (uint8_t *)tx_buf;
    req.data_phase.len = len;

    return chry_spi_transfer(nandflash->host, &req);
}

static int chry_nandflash_command(chry_nandflash_t *nandflash, uint8_t cmd,
                                  uint32_t address, uint8_t address_bytes,
                                  uint8_t dummy_bytes, uint8_t data_lines,
                                  const uint8_t *tx_buf, uint8_t *rx_buf, uint32_t len)
{
    return chry_nandflash_transfer(nandflash, cmd, address, address_bytes, CHRY_SPI_ADDRMODE_1LINES,
                                   dummy_bytes, data_lines, tx_buf, rx_buf, len);
}

int chry_nandflash_get_feature(chry_nandflash_t *nandflash, uint8_t address, uint8_t *value)
{
    if (nandflash == NULL || nandflash->host == NULL || value == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }

    return chry_nandflash_command(nandflash, NANDFLASH_CMD_GET_FEATURE, address,
                                  CHRY_SPI_ADDRSIZE_8BITS, 0U, CHRY_SPI_DATAMODE_1LINES,
                                  NULL, value, sizeof(*value));
}

static int chry_nandflash_wait_ready(chry_nandflash_t *nandflash, uint32_t timeout_us, uint8_t *status)
{
    uint32_t start;
    int ret;

    /* All supplied datasheets allow up to 500 us for reset during erase. */
    start = chry_spi_get_time_us();
    do {
        ret = chry_nandflash_get_feature(nandflash, NANDFLASH_FEATURE_STATUS, status);
        if (ret != 0) {
            return ret;
        }
        if ((*status & NANDFLASH_STATUS_BUSY) == 0U) {
            return 0;
        }
    } while ((uint32_t)(chry_spi_get_time_us() - start) < timeout_us);

    return -CHRY_SPI_ERR_TIMEOUT;
}

static int chry_nandflash_write_enable(chry_nandflash_t *nandflash)
{
    uint8_t status;
    int ret;

    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_WRITE_ENABLE, 0U, CHRY_SPI_ADDRSIZE_NONE,
                                 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_get_feature(nandflash, NANDFLASH_FEATURE_STATUS, &status);
    if (ret != 0) {
        return ret;
    }
    if ((status & NANDFLASH_STATUS_WEL) == 0U) {
        return -CHRY_SPI_ERR_IO;
    }

    return 0;
}

static int chry_nandflash_update_feature(chry_nandflash_t *nandflash, uint8_t address,
                                         uint8_t mask, uint8_t value)
{
    uint8_t old_value;
    uint8_t new_value;
    uint8_t status;
    int ret;

    ret = chry_nandflash_get_feature(nandflash, address, &old_value);
    if (ret != 0) {
        return ret;
    }
    new_value = (old_value & (uint8_t)~mask) | (value & mask);
    if (new_value == old_value) {
        return 0;
    }

    ret = chry_nandflash_write_enable(nandflash);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_SET_FEATURE, address,
                                 CHRY_SPI_ADDRSIZE_8BITS, 0U, CHRY_SPI_DATAMODE_1LINES,
                                 &new_value, NULL, sizeof(new_value));
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, CHRY_NANDFLASH_READY_US, &status);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_get_feature(nandflash, address, &old_value);
    if (ret != 0) {
        return ret;
    }
    if ((old_value & mask) != (new_value & mask)) {
        return -CHRY_SPI_ERR_IO;
    }

    return 0;
}

static int chry_nandflash_validate(chry_nandflash_t *nandflash, uint32_t block,
                                   uint32_t page, uint32_t column, const uint8_t *buf, uint32_t len)
{
    uint32_t page_bytes;

    if (nandflash == NULL || nandflash->chip == NULL || nandflash->host == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (nandflash->host->iomode > CHRY_SPI_IOMODE_QUAD) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (buf == NULL && len != 0U) {
        return -CHRY_SPI_ERR_INVAL;
    }

    page_bytes = nandflash->chip->page_size + nandflash->chip->spare_size;
    if (block >= nandflash->chip->block_count || page >= nandflash->chip->pages_per_block ||
        column > page_bytes || len > page_bytes - column) {
        return -CHRY_SPI_ERR_RANGE;
    }

    return 0;
}

static void chry_nandflash_select_commands(chry_nandflash_t *nandflash)
{
    const nand_chip_param_t *chip = nandflash->chip;

    nandflash->read_opcode = NANDFLASH_CMD_FAST_READ_1_1_1_3B;
    nandflash->read_address_lines = CHRY_SPI_ADDRMODE_1LINES;
    nandflash->read_lines = CHRY_SPI_DATAMODE_1LINES;
    nandflash->read_dummy_bytes = 1U;
    nandflash->program_opcode = NANDFLASH_CMD_PROGRAM_DATA_LOAD;
    nandflash->program_address_lines = CHRY_SPI_ADDRMODE_1LINES;
    nandflash->program_lines = CHRY_SPI_DATAMODE_1LINES;

    if (nandflash->host->iomode == CHRY_SPI_IOMODE_DUAL) {
        nandflash->read_opcode = chip->read_dual_opcode;
        nandflash->read_address_lines = chip->read_dual_opcode == NANDFLASH_CMD_FAST_READ_1_2_2_3B ?
                                            CHRY_SPI_ADDRMODE_2LINES :
                                            CHRY_SPI_ADDRMODE_1LINES;
        nandflash->read_lines = CHRY_SPI_DATAMODE_2LINES;
    } else if (nandflash->host->iomode == CHRY_SPI_IOMODE_QUAD) {
        nandflash->read_opcode = chip->read_quad_opcode;
        nandflash->read_address_lines = chip->read_quad_opcode == NANDFLASH_CMD_FAST_READ_1_4_4_3B ?
                                            CHRY_SPI_ADDRMODE_4LINES :
                                            CHRY_SPI_ADDRMODE_1LINES;

        /* ZB35Q01A EBh needs 2 dummy clocks (1 byte on four lines),
         * W25N01GV/FM25S01A need 4 clocks (2 bytes). Stored per device.
         */
        nandflash->read_dummy_bytes = chip->read_quad_dummy_bytes;
        nandflash->read_lines = CHRY_SPI_DATAMODE_4LINES;

        /* 32h resets the cache before loading. 72h is random load and must
         * not replace it for a standalone page program.
         */
        nandflash->program_opcode = NANDFLASH_CMD_QUAD_PROGRAM_DATA_LOAD;
        nandflash->program_lines = CHRY_SPI_DATAMODE_4LINES;
    }
}

int chry_nandflash_init(chry_nandflash_t *nandflash,
                        struct chry_spi_host *host,
                        uint16_t cs_pin,
                        uint32_t freq)
{
    const nand_chip_param_t *chip;
    const nand_chip_param_t *candidate;
    const nand_chip_table_t *table;
    uint8_t id[NAND_CHIP_ID_MAX_LEN] = { 0U };
    uint8_t status;
    uint32_t operating_freq;
    uint32_t start;
    uint32_t i;
    uint32_t j;
    uint8_t id_address_bytes;
    uint8_t id_dummy_cycles;
    int ret;

    if (nandflash == NULL || host == NULL || freq == 0U) {
        return -CHRY_SPI_ERR_INVAL;
    }

    memset(nandflash, 0, sizeof(*nandflash));
    nandflash->host = host;
    nandflash->cs_pin = cs_pin;
    nandflash->freq = freq < CHRY_NANDFLASH_PROBE_HZ ? freq : CHRY_NANDFLASH_PROBE_HZ;

    chry_spi_cs_init(host, cs_pin);
    ret = chry_spi_set_frequency(host, nandflash->freq);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_RESET, 0U, CHRY_SPI_ADDRSIZE_NONE,
                                 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }

    start = chry_spi_get_time_us();
    while ((uint32_t)(chry_spi_get_time_us() - start) < CHRY_NANDFLASH_RESET_US) {
    }
    ret = chry_nandflash_wait_ready(nandflash, CHRY_NANDFLASH_READY_US, &status);
    if (ret != 0) {
        return ret;
    }

    chip = NULL;
    id_address_bytes = 0xFFU;
    id_dummy_cycles = 0xFFU;
    for (i = 0U; i < nand_chip_table_count && chip == NULL; i++) {
        table = nand_chip_tables[i];
        for (j = 0U; j < table->count; j++) {
            candidate = &table->chips[j];

            /* Read once per wire format, not once per device in the table. */
            if (id_address_bytes != candidate->id_address_bytes ||
                id_dummy_cycles != candidate->id_dummy_cycles) {
                id_address_bytes = candidate->id_address_bytes;
                id_dummy_cycles = candidate->id_dummy_cycles;
                ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_READ_JEDEC_ID, 0U,
                                             id_address_bytes, id_dummy_cycles / 8U,
                                             CHRY_SPI_DATAMODE_1LINES, NULL, id, sizeof(id));
                if (ret != 0) {
                    printf("[nandflash] read ID failed (%d)\n", ret);
                    return ret;
                }
            }

            if (memcmp(id, candidate->id, candidate->id_len) == 0) {
                chip = candidate;
                break;
            }
        }
    }
    if (chip == NULL) {
        printf("[nandflash] no supported device detected, ID %02X %02X %02X\n", (unsigned)id[0], (unsigned)id[1], (unsigned)id[2]);
        return -CHRY_SPI_ERR_SUPPORT;
    }

    ret = chry_nandflash_update_feature(nandflash, NANDFLASH_FEATURE_BLOCK_LOCK,
                                        chip->protection_mask, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_update_feature(nandflash, NANDFLASH_FEATURE_CONFIGURATION,
                                        chip->configuration_mask | CHRY_NANDFLASH_OTP_ENABLE,
                                        chip->configuration_value);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_WRITE_DISABLE, 0U, CHRY_SPI_ADDRSIZE_NONE,
                                 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }

    operating_freq = freq < chip->max_spi_hz ? freq : chip->max_spi_hz;
    if (operating_freq != nandflash->freq) {
        ret = chry_spi_set_frequency(host, operating_freq);
        if (ret != 0) {
            return ret;
        }
    }

    nandflash->freq = operating_freq;
    nandflash->chip = chip;
    chry_nandflash_select_commands(nandflash);

    printf("[nandflash] chip name: %s\n", chip->name);
    printf("[nandflash] page size: %u bytes, spare size: %u bytes\n", (unsigned int)chip->page_size, (unsigned int)chip->spare_size);
    printf("[nandflash] block count: %u\n", (unsigned int)chip->block_count);
    printf("[nandflash] pages per block: %u\n", (unsigned)chip->pages_per_block);
    printf("[nandflash] program opcode: 0x%02X, mode: 1-%u-%u\n",
           (unsigned)nandflash->program_opcode, (unsigned)nandflash->program_address_lines,
           (unsigned)nandflash->program_lines);
    printf("[nandflash] read opcode: 0x%02X, mode: 1-%u-%u, dummy: %u bytes\n",
           (unsigned)nandflash->read_opcode, (unsigned)nandflash->read_address_lines,
           (unsigned)nandflash->read_lines, (unsigned)nandflash->read_dummy_bytes);
    return 0;
}

int chry_nandflash_erase(chry_nandflash_t *nandflash, uint32_t block)
{
    uint8_t status;
    int ret;

    ret = chry_nandflash_validate(nandflash, block, 0U, 0U, NULL, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, nandflash->chip->erase_max_us + CHRY_NANDFLASH_TIMEOUT_MARGIN, &status);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_write_enable(nandflash);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_BLOCK_ERASE_3B,
                                 block * nandflash->chip->pages_per_block,
                                 CHRY_SPI_ADDRSIZE_24BITS, 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, nandflash->chip->erase_max_us + CHRY_NANDFLASH_TIMEOUT_MARGIN, &status);
    if (ret != 0) {
        return ret;
    }

    return (status & NANDFLASH_STATUS_ERASE_FAIL) ? -CHRY_SPI_ERR_ERASE_FAIL : 0;
}

int chry_nandflash_read(chry_nandflash_t *nandflash,
                        uint32_t block,
                        uint32_t page,
                        uint32_t column,
                        uint8_t *buf,
                        uint32_t len)
{
    uint8_t status;
    int ret;
    int ecc_ret;

    ret = chry_nandflash_validate(nandflash, block, page, column, buf, len);
    if (ret != 0 || len == 0U) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, CHRY_NANDFLASH_READY_US, &status);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_PAGE_DATA_READ_INTO_CACHE_3B,
                                 block * nandflash->chip->pages_per_block + page,
                                 CHRY_SPI_ADDRSIZE_24BITS, 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, CHRY_NANDFLASH_READY_US, &status);
    if (ret != 0) {
        return ret;
    }
    ecc_ret = nandflash->chip->ecc_get_status(nandflash, status);
    if (ecc_ret < 0 && ecc_ret != -CHRY_SPI_ERR_ECC) {
        return ecc_ret;
    }

    ret = chry_nandflash_transfer(nandflash, nandflash->read_opcode, column, CHRY_SPI_ADDRSIZE_16BITS,
                                   nandflash->read_address_lines, nandflash->read_dummy_bytes,
                                   nandflash->read_lines, NULL, buf, len);
    if (ret != 0) {
        return ret;
    }

    /* Keep data available for bad-block checks even on uncorrectable ECC. */
    return ecc_ret < 0 ? ecc_ret : 0;
}

int chry_nandflash_write(chry_nandflash_t *nandflash,
                         uint32_t block,
                         uint32_t page,
                         uint32_t column,
                         const uint8_t *buf,
                         uint32_t len)
{
    uint8_t status;
    int ret;

    ret = chry_nandflash_validate(nandflash, block, page, column, buf, len);
    if (ret != 0 || len == 0U) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, nandflash->chip->program_max_us + CHRY_NANDFLASH_TIMEOUT_MARGIN, &status);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_write_enable(nandflash);
    if (ret != 0) {
        return ret;
    }

    ret = chry_nandflash_transfer(nandflash, nandflash->program_opcode, column, CHRY_SPI_ADDRSIZE_16BITS,
                                  nandflash->program_address_lines, 0U, nandflash->program_lines, buf, NULL, len);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_command(nandflash, NANDFLASH_CMD_PROGRAM_EXECUTE_3B,
                                 block * nandflash->chip->pages_per_block + page,
                                 CHRY_SPI_ADDRSIZE_24BITS, 0U, CHRY_SPI_DATAMODE_NONE, NULL, NULL, 0U);
    if (ret != 0) {
        return ret;
    }
    ret = chry_nandflash_wait_ready(nandflash, nandflash->chip->program_max_us + CHRY_NANDFLASH_TIMEOUT_MARGIN, &status);
    if (ret != 0) {
        return ret;
    }

    return (status & NANDFLASH_STATUS_PROGRAM_FAIL) ? -CHRY_SPI_ERR_PROGRAM_FAIL : 0;
}

int chry_nandflash_spare_get_user(chry_nandflash_t *nandflash, uint32_t section,
                                  nand_spare_region_t *region)
{
    if (nandflash == NULL || nandflash->chip == NULL || region == NULL) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (nandflash->chip->spare_get_user == NULL) {
        return -CHRY_SPI_ERR_SUPPORT;
    }

    return nandflash->chip->spare_get_user(nandflash->chip, section, region);
}

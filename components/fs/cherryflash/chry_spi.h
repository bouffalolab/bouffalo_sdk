/*
 * Copyright (c) 2024, sakumisu
 * Copyright (c) 2024, RCSN
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef CHRY_SPI_H
#define CHRY_SPI_H

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

#define CHRY_SPI_ERR_NOMEM        1
#define CHRY_SPI_ERR_INVAL        2
#define CHRY_SPI_ERR_RANGE        3
#define CHRY_SPI_ERR_IO           4
#define CHRY_SPI_ERR_SUPPORT      5
#define CHRY_SPI_ERR_TIMEOUT      6
#define CHRY_SPI_ERR_ECC          7
#define CHRY_SPI_ERR_PROGRAM_FAIL 8
#define CHRY_SPI_ERR_ERASE_FAIL   9

#define CHRY_SPI_CMDMODE_NONE   0
#define CHRY_SPI_CMDMODE_1LINES 1

#define CHRY_SPI_ADDRMODE_NONE   0
#define CHRY_SPI_ADDRMODE_1LINES 1
#define CHRY_SPI_ADDRMODE_2LINES 2
#define CHRY_SPI_ADDRMODE_4LINES 4
#define CHRY_SPI_ADDRMODE_8LINES 8

#define CHRY_SPI_ADDRSIZE_NONE   0
#define CHRY_SPI_ADDRSIZE_8BITS  1
#define CHRY_SPI_ADDRSIZE_16BITS 2
#define CHRY_SPI_ADDRSIZE_24BITS 3
#define CHRY_SPI_ADDRSIZE_32BITS 4

#define CHRY_SPI_DATAMODE_NONE   0
#define CHRY_SPI_DATAMODE_1LINES 1
#define CHRY_SPI_DATAMODE_2LINES 2
#define CHRY_SPI_DATAMODE_4LINES 4
#define CHRY_SPI_DATAMODE_8LINES 8

#define CHRY_SPI_DATA_WRITE 0
#define CHRY_SPI_DATA_READ  1

#define CHRY_SPI_FORMAT_MODE0 0
#define CHRY_SPI_FORMAT_MODE1 1
#define CHRY_SPI_FORMAT_MODE2 2
#define CHRY_SPI_FORMAT_MODE3 3

#define CHRY_SPI_IOMODE_SINGLE 0
#define CHRY_SPI_IOMODE_DUAL   1
#define CHRY_SPI_IOMODE_QUAD   2
#define CHRY_SPI_IOMODE_OCTAL  3

struct chry_spi_request {
    uint16_t cs_pin;
    uint32_t freq;

    struct {
        uint8_t cmd;
        uint8_t cmd_mode;
    } cmd_phase;

    struct {
        uint32_t addr;
        uint8_t addr_mode;
        uint8_t addr_size;
    } addr_phase;

    struct {
        uint8_t dummy_bytes;
    } dummy_phase;

    struct {
        uint8_t direction;
        uint8_t data_mode;
        uint8_t *buf;
        uint32_t len;
    } data_phase;
};

struct chry_spi_host {
    uint32_t spi_idx;
    uint8_t iomode;
    uint8_t format;
    bool dma_enable;
    void *user_data;
};

#ifdef __cplusplus
extern "C" {
#endif

int chry_spi_init(struct chry_spi_host *host);
int chry_spi_deinit(struct chry_spi_host *host);
void chry_spi_cs_init(struct chry_spi_host *host, uint16_t cs_pin);
int chry_spi_set_frequency(struct chry_spi_host *host, uint32_t freq);
int chry_spi_transfer(struct chry_spi_host *host, struct chry_spi_request *req);
uint32_t chry_spi_get_time_us(void);

#ifdef __cplusplus
}
#endif

#endif

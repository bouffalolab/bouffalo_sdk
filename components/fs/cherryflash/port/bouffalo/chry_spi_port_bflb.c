/* Copyright (c) 2026 Bouffalo Lab
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include "chry_spi_port_bflb.h"
#include "bflb_gpio.h"
#include "bflb_mtimer.h"

static chry_spi_bflb_port_t *get_port(struct chry_spi_host *host)
{
    return host ? (chry_spi_bflb_port_t *)host->user_data : NULL;
}

static bool valid_port(chry_spi_bflb_port_t *port)
{
    return port && port->spi && port->gpio && (!!port->lock == !!port->unlock);
}

static bool supported_host(struct chry_spi_host *host)
{
    return host->iomode == CHRY_SPI_IOMODE_SINGLE && !host->dma_enable &&
           (host->format == CHRY_SPI_FORMAT_MODE0 || host->format == CHRY_SPI_FORMAT_MODE3);
}

static int transfer_result(int result)
{
    if (result == -ETIMEDOUT) {
        return -CHRY_SPI_ERR_TIMEOUT;
    }
    return result ? -CHRY_SPI_ERR_IO : 0;
}

static void lock_bus(chry_spi_bflb_port_t *port)
{
    if (port->lock) {
        port->lock(port->lock_ctx);
    }
}

static void unlock_bus(chry_spi_bflb_port_t *port)
{
    if (port->unlock) {
        port->unlock(port->lock_ctx);
    }
}

static int configure(struct chry_spi_host *host, chry_spi_bflb_port_t *port, uint32_t frequency)
{
    struct bflb_spi_config_s config = {
        .freq = frequency,
        .role = SPI_ROLE_MASTER,
        .mode = host->format == CHRY_SPI_FORMAT_MODE3 ? SPI_MODE3 : SPI_MODE0,
        .data_width = SPI_DATA_WIDTH_8BIT,
        .bit_order = SPI_BIT_MSB,
        .byte_order = SPI_BYTE_LSB,
        .tx_fifo_threshold = 0,
        .rx_fifo_threshold = 0,
    };

    bflb_spi_init(port->spi, &config);
    int ret = bflb_spi_feature_control(port->spi, SPI_CMD_SET_CS_DISABLE, 1);

    if (ret) {
        /* Do not trust cached settings after a partially configured bus. */
        port->frequency = 0;
        return transfer_result(ret);
    }
    port->frequency = frequency;
    port->format = host->format;
    return 0;
}

int chry_spi_init(struct chry_spi_host *host)
{
    chry_spi_bflb_port_t *port = get_port(host);

    if (!valid_port(port) || port->initialized) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (!supported_host(host)) {
        return -CHRY_SPI_ERR_SUPPORT;
    }

    lock_bus(port);
    int ret = configure(host, port, port->frequency ? port->frequency : 8000000U);

    port->initialized = !ret;
    unlock_bus(port);
    return ret;
}

int chry_spi_deinit(struct chry_spi_host *host)
{
    chry_spi_bflb_port_t *port = get_port(host);

    if (!valid_port(port) || !port->initialized) {
        return -CHRY_SPI_ERR_INVAL;
    }
    lock_bus(port);
    bflb_spi_deinit(port->spi);
    port->initialized = false;
    unlock_bus(port);
    return 0;
}

void chry_spi_cs_init(struct chry_spi_host *host, uint16_t cs_pin)
{
    chry_spi_bflb_port_t *port = get_port(host);

    if (!valid_port(port) || !port->initialized || cs_pin >= GPIO_PIN_MAX) {
        return;
    }
    lock_bus(port);
    /* Preload the output latch before enabling the active-low CS output. */
    bflb_gpio_set(port->gpio, cs_pin);
    bflb_gpio_init(port->gpio, cs_pin, GPIO_OUTPUT | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1);
    unlock_bus(port);
}

int chry_spi_set_frequency(struct chry_spi_host *host, uint32_t frequency)
{
    chry_spi_bflb_port_t *port = get_port(host);

    if (!valid_port(port) || !port->initialized || !frequency) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (!supported_host(host)) {
        return -CHRY_SPI_ERR_SUPPORT;
    }
    int ret = 0;

    lock_bus(port);
    if (port->lock || port->frequency != frequency || port->format != host->format) {
        ret = configure(host, port, frequency);
    }
    unlock_bus(port);
    return ret;
}

static int validate_request(struct chry_spi_host *host, struct chry_spi_request *req)
{
    chry_spi_bflb_port_t *port = get_port(host);

    if (!valid_port(port) || !port->initialized || !req || !req->freq ||
        (req->data_phase.len && !req->data_phase.buf)) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (req->cs_pin >= GPIO_PIN_MAX || req->addr_phase.addr_size > CHRY_SPI_ADDRSIZE_32BITS) {
        return -CHRY_SPI_ERR_RANGE;
    }
    if (!supported_host(host) ||
        (req->cmd_phase.cmd_mode != CHRY_SPI_CMDMODE_NONE && req->cmd_phase.cmd_mode != CHRY_SPI_CMDMODE_1LINES) ||
        req->addr_phase.addr_mode != (req->addr_phase.addr_size ? CHRY_SPI_ADDRMODE_1LINES : CHRY_SPI_ADDRMODE_NONE) ||
        req->data_phase.data_mode != (req->data_phase.len ? CHRY_SPI_DATAMODE_1LINES : CHRY_SPI_DATAMODE_NONE)) {
        return -CHRY_SPI_ERR_SUPPORT;
    }
    if (req->data_phase.direction != CHRY_SPI_DATA_READ && req->data_phase.direction != CHRY_SPI_DATA_WRITE) {
        return -CHRY_SPI_ERR_INVAL;
    }
    if (req->addr_phase.addr_size && req->addr_phase.addr_size < CHRY_SPI_ADDRSIZE_32BITS &&
        (req->addr_phase.addr >> (req->addr_phase.addr_size * 8U))) {
        return -CHRY_SPI_ERR_RANGE;
    }
    if (!req->cmd_phase.cmd_mode && !req->addr_phase.addr_size && !req->dummy_phase.dummy_bytes &&
        !req->data_phase.len) {
        return -CHRY_SPI_ERR_INVAL;
    }
    return 0;
}

int chry_spi_transfer(struct chry_spi_host *host, struct chry_spi_request *req)
{
    int ret = validate_request(host, req);

    if (ret) {
        return ret;
    }

    chry_spi_bflb_port_t *port = get_port(host);
    uint8_t header[5];
    uint32_t size = 0;
    uint8_t dummy[16] = { 0 };
    uint32_t remaining = req->dummy_phase.dummy_bytes;

    if (req->cmd_phase.cmd_mode) {
        header[size++] = req->cmd_phase.cmd;
    }
    for (uint32_t i = req->addr_phase.addr_size; i > 0; i--) {
        header[size++] = (uint8_t)(req->addr_phase.addr >> ((i - 1U) * 8U));
    }

    lock_bus(port);
    /* Another bus client may have reconfigured this controller. */
    if (port->lock || port->frequency != req->freq || port->format != host->format) {
        ret = configure(host, port, req->freq);
        if (ret) {
            unlock_bus(port);
            return ret;
        }
    }
    bflb_gpio_reset(port->gpio, req->cs_pin);
    if (size) {
        ret = bflb_spi_poll_exchange(port->spi, header, NULL, size);
    }
    while (!ret && remaining) {
        uint32_t bytes = remaining > sizeof(dummy) ? sizeof(dummy) : remaining;
        ret = bflb_spi_poll_exchange(port->spi, dummy, NULL, bytes);
        remaining -= bytes;
    }
    if (!ret && req->data_phase.len) {
        const void *tx = req->data_phase.direction == CHRY_SPI_DATA_WRITE ? req->data_phase.buf : NULL;
        void *rx = req->data_phase.direction == CHRY_SPI_DATA_READ ? req->data_phase.buf : NULL;

        ret = bflb_spi_poll_exchange(port->spi, tx, rx, req->data_phase.len);
    }
    bflb_gpio_set(port->gpio, req->cs_pin);
    if (ret) {
        /* Reinitialize FIFO/controller settings before a retry. */
        port->frequency = 0;
    }
    unlock_bus(port);

    return transfer_result(ret);
}

uint32_t chry_spi_get_time_us(void)
{
    return (uint32_t)bflb_mtimer_get_time_us();
}

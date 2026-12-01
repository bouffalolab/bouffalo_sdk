#ifndef AT_SPI_DMA_H
#define AT_SPI_DMA_H

#include <stdbool.h>
#include <stdint.h>

#define AT_SPI_DMA_MAX_PAYLOAD 4092

struct bflb_device_s;

bool at_spi_dma_open(unsigned mode);
void at_spi_dma_close(struct bflb_device_s *spi);
bool at_spi_dma_get_buffers(uint8_t **tx, uint8_t **rx);
int at_spi_dma_exchange(struct bflb_device_s *spi, unsigned n);

#endif

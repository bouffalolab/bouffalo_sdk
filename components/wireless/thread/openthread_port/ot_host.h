#ifndef OT_HOST_H
#define OT_HOST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The co-processor did not answer a probe; a product port may override this weak hook. */
void ot_rcpHostNoResponse(void);

typedef struct {
    const char *uart_name;
    const char *dma_rx_name;
    const char *dma_tx_name;
    uint32_t    baudrate;
    uint8_t     tx_pin;
    uint8_t     rx_pin;
    uint8_t     rts_pin;
    uint8_t     cts_pin;
    uint8_t     reset_pin;
    uint8_t     boot_pin;
} ot_rcp_host_config_t;

#define OT_RCP_HOST_GPIO_NONE 0xFF

void ot_rcpHostSetConfig(const ot_rcp_host_config_t *config);

#ifdef __cplusplus
}
#endif

#endif // OT_HOST_H

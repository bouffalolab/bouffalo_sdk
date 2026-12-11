#ifndef OT_RCP_HOST_H
#define OT_RCP_HOST_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OT_RCP_HOST_GPIO_NONE 0xFF

/* Board wiring of the spinel link to the radio co-processor. */
typedef struct {
    const char *uart_name;   /* e.g. "uart1" */
    const char *dma_rx_name; /* e.g. "dma0_ch2" */
    const char *dma_tx_name; /* e.g. "dma0_ch3" */
    uint32_t    baudrate;
    uint8_t     tx_pin;
    uint8_t     rx_pin;
    uint8_t     rts_pin;   /* OT_RCP_HOST_GPIO_NONE: no flow control */
    uint8_t     cts_pin;   /* OT_RCP_HOST_GPIO_NONE: no flow control */
    uint8_t     reset_pin; /* drives the co-processor chip enable */
    uint8_t     boot_pin;  /* drives the co-processor bootstrap pin */
} ot_rcp_host_config_t;

/* Must run before ot_radioInit(); the config is copied. */
void ot_rcpHostSetConfig(const ot_rcp_host_config_t *config);

/* The co-processor did not answer a probe, at start-up (ot_radioInit()) or when OpenThread asks
 * for a hardware reset; called again after each further failed probe. The default reboots; a
 * product may return instead, and the probe is repeated. */
void ot_rcpHostNoResponse(void);

/* Version string the co-processor reported; NULL before ot_radioInit() has run. */
const char *ot_rcpHostGetVersion(void);

#ifdef __cplusplus
}
#endif

#endif // OT_RCP_HOST_H

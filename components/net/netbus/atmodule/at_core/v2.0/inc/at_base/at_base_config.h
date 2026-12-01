/**
  ******************************************************************************
  * @file    at_base_config.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_BASE_CONFIG_H
#define AT_BASE_CONFIG_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AT_CONFIG_KEY_SYS_MSG "SYSMSG"
#define AT_CONFIG_KEY_TRANSINTVL "TRANSINTVL"
#define AT_CONFIG_KEY_UART_DEF "UART_DEF"
#define BASE_TRANSINTVL_DEFAULT_MS 20U
#define BASE_TRANSINTVL_MAX_MS 1000U

typedef struct {
    int baudrate;
    uint8_t databits;
    uint8_t stopbits;
    uint8_t parity;
    uint8_t flow_control;
}base_uart_cfg;

typedef struct {
    union {
        struct {
            uint8_t quit_throughput_msg:1;
            uint8_t link_msg_type:1;
            uint8_t link_state_msg:1;
        } bit;
        uint8_t byte;
    };
    uint8_t syslog;
} base_sysmsg_cfg;

typedef uint8_t base_sysmsgfilter_cfg;

typedef struct base_sysmsgfilter_entry base_sysmsgfilter_entry;

typedef struct {
    uint8_t direct;
    uint32_t address;
    uint32_t write_value;
} base_sysreg_cfg;

typedef enum {
    BASE_SLEEP_MODE_DISABLE = 0,
    BASE_SLEEP_MODE_MODEM,
    BASE_SLEEP_MODE_LIGHT,
    BASE_SLEEP_MODE_MODEM_LISTEN_INTERVAL
} base_sleep_mode;

typedef struct {
    uint8_t wakeup_valid;
    uint8_t wakeup_source;
    uint8_t wakeup_gpio;
    uint8_t wakeup_level;
    uint32_t wakeup_sleep_time;
}base_sleepwk_cfg;

typedef struct {
    base_uart_cfg uart_cfg;
    base_uart_cfg uart_def_cfg;
    base_uart_cfg uart_factory_cfg;
    uint8_t uart_def_valid;
    base_sysmsg_cfg sysmsg_cfg;
    base_sysmsgfilter_cfg sysmsgfilter_cfg;
    base_sysmsgfilter_entry *sysmsgfilter_rules;
#ifndef CONFIG_ATMODULE_NETWORK
    int64_t systime_stamp;
#endif
    uint16_t trans_interval_ms;
    base_sleep_mode sleep_mode;
    base_sleepwk_cfg sleepwk_cfg;
}base_config;

extern base_config *at_base_config;
    
int at_base_config_init(void);

int at_base_config_save(const char *key);

int at_base_config_default(void);

int64_t at_base_time_get_ms(void);
void at_base_time_set_ms(int64_t utc_ms);

#ifdef __cplusplus
}
#endif

#endif/* AT_BASE_CONFIG_H */


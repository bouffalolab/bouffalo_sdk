/**
  ******************************************************************************
  * @file    at_wifi_config.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <FreeRTOS.h>
#include <task.h>
//#ifdef EASYFLASH_ENABLE
#include "lfs_kv.h"
//#endif
//#include <bx_rtc.h>

#include "at_main.h"
#include "at_core.h"
#include "at_config.h"
#include "at_base_config.h"
#include "at_base_sysmsgfilter.h"
#include "at_kv.h"
#include "at_pal.h"
#include "at_port.h"
#ifdef CONFIG_ATMODULE_NETWORK
#include "at_net_sntp.h"
#endif

base_config *at_base_config = NULL;

int64_t at_base_time_get_ms(void)
{
#ifdef CONFIG_ATMODULE_NETWORK
    uint32_t seconds, usec;
    sntp_get_time(&seconds, &usec);
    return (int64_t)seconds * 1000 + usec / 1000;
#else
    taskENTER_CRITICAL();
    int64_t utc_ms = at_base_config->systime_stamp + (int64_t)at_current_ms_get();
    taskEXIT_CRITICAL();
    return utc_ms;
#endif
}

void at_base_time_set_ms(int64_t utc_ms)
{
#ifdef CONFIG_ATMODULE_NETWORK
    sntp_set_time(utc_ms / 1000, (utc_ms % 1000) * 1000);
#else
    taskENTER_CRITICAL();
    at_base_config->systime_stamp = utc_ms - (int64_t)at_current_ms_get();
    taskEXIT_CRITICAL();
#endif
}

int at_base_config_init(void)
{
    int64_t sys_store = 1;

    at_kv_get_number("factory_param", "sys_store", AT_KV_U8, &sys_store);
    at->store = (sys_store != 0);

    if (at_base_sysmsgfilter_init() != 0) {
        return -1;
    }

    at_base_config = (base_config *)at_malloc(sizeof(base_config));
    if (at_base_config == NULL) {
        AT_CMD_PRINTF("Failed to allocate memory for at_base_config\r\n");
        at_base_sysmsgfilter_deinit();
        return -1;
    }

    memset(at_base_config, 0, sizeof(base_config));
#if defined(CONFIG_ATMODULE_UART) && CONFIG_ATMODULE_UART
    if (at_port_para_get(&at_base_config->uart_cfg.baudrate,
                         &at_base_config->uart_cfg.databits,
                         &at_base_config->uart_cfg.stopbits,
                         &at_base_config->uart_cfg.parity,
                         &at_base_config->uart_cfg.flow_control) != 0) {
        at_free(at_base_config);
        at_base_config = NULL;
        return -1;
    }

    at_base_config->uart_factory_cfg = at_base_config->uart_cfg;
    at_base_config->uart_def_cfg = at_base_config->uart_factory_cfg;
    at_base_config->uart_def_valid = 1;

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    base_uart_cfg saved_uart;

    if (at_config_read(AT_CONFIG_KEY_UART_DEF, &saved_uart, sizeof(saved_uart))) {
        if (at_port_uart_config_validate(saved_uart.baudrate,
                                         saved_uart.databits,
                                         saved_uart.stopbits,
                                         saved_uart.parity,
                                         saved_uart.flow_control) == 0) {
            at_base_config->uart_def_cfg = saved_uart;
        } else {
            AT_CMD_PRINTF(
                "UART_DEF: invalid saved configuration; "
                "using boot defaults\r\n");
        }
    }
#endif
#endif

#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    base_sysmsg_cfg saved_sysmsg = {0};

    if (at_config_read(AT_CONFIG_KEY_SYS_MSG, &saved_sysmsg, sizeof(saved_sysmsg))) {
        if (saved_sysmsg.byte <= 7 && saved_sysmsg.syslog <= 1) {
            at_base_config->sysmsg_cfg = saved_sysmsg;
        }
    } else {
        uint8_t legacy_sysmsg = 0;

        /* Old records contain only SYSMSG; SYSLOG keeps its default value. */
        if (at_config_read(AT_CONFIG_KEY_SYS_MSG, &legacy_sysmsg, sizeof(legacy_sysmsg)) && legacy_sysmsg <= 7) {
            at_base_config->sysmsg_cfg.byte = legacy_sysmsg;
        }
    }
#endif

    //bx_rtc_init();
    at_base_config->trans_interval_ms = BASE_TRANSINTVL_DEFAULT_MS;
    #if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
        if (!at_config_read(AT_CONFIG_KEY_TRANSINTVL, &at_base_config->trans_interval_ms,
                            sizeof(at_base_config->trans_interval_ms)) ||
            at_base_config->trans_interval_ms > BASE_TRANSINTVL_MAX_MS) {
            at_base_config->trans_interval_ms = BASE_TRANSINTVL_DEFAULT_MS;
        }
    #endif
    at_base_config->sleep_mode = BASE_SLEEP_MODE_DISABLE;
    return 0;
}

int at_base_config_save(const char *key)
{
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && (CONFIG_ATMODULE_CONFIG_STORAGE)
    if (strcmp(key, AT_CONFIG_KEY_UART_DEF) == 0) {
        return at_config_write(key, &at_base_config->uart_def_cfg, sizeof(base_uart_cfg));
    }
    if (strcmp(key, AT_CONFIG_KEY_SYS_MSG) == 0)
        return at_config_write(key, &at_base_config->sysmsg_cfg, sizeof(base_sysmsg_cfg));
    if (strcmp(key, AT_CONFIG_KEY_TRANSINTVL) == 0) {
        return at_config_write(key, &at_base_config->trans_interval_ms, sizeof(at_base_config->trans_interval_ms));
    }
#endif

    return 0;
}

int at_base_config_default(void)
{
#if defined(CONFIG_ATMODULE_CONFIG_STORAGE) && CONFIG_ATMODULE_CONFIG_STORAGE
    /* Delete UART_DEF last to keep its cache valid on earlier failures. */
    if (at_config_delete(AT_CONFIG_KEY_SYS_MSG) != 1 ||
        at_config_delete(AT_CONFIG_KEY_TRANSINTVL) != 1 ||
        at_config_delete(AT_CONFIG_KEY_UART_DEF) != 1) {
        return -1;
    }
#endif

    at_base_config->uart_def_cfg = at_base_config->uart_factory_cfg;
    at_base_config->uart_def_valid = 1;
    memset(&at_base_config->sysmsg_cfg, 0, sizeof(base_sysmsg_cfg));
    at->syslog = 0;
    at_base_config->trans_interval_ms = BASE_TRANSINTVL_DEFAULT_MS;
    at_base_sysmsgfilter_reset();

    return 0;
}

/**
  ******************************************************************************
  * @file    at_wifi_cmd.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_WIFI_CMD_H
#define AT_WIFI_CMD_H

#ifdef __cplusplus
extern "C" {
#endif

bool at_wifi_cmd_regist(void);

#ifdef AT_NET_WEBSERVER
#include "at_wifi_mgmr.h"
int at_wifi_scan_records(void *env, void (*cb)(void *, const at_wifi_mgmr_scan_item_t *));
#endif

#ifdef __cplusplus
}
#endif

#endif/* AT_WIFI_CMD_H */


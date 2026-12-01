/**
  ******************************************************************************
  * @file    at_net_cmd.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_NET_CMD_H
#define AT_NET_CMD_H

#ifdef __cplusplus
extern "C" {
#endif

bool at_net_cmd_regist(void);
#ifdef AT_NET_WEBSERVER
int at_setup_webserver(int argc, const char **argv);
int at_webserver_stop(void);
#endif

#ifdef __cplusplus
}
#endif

#endif/* AT_NET_CMD_H */


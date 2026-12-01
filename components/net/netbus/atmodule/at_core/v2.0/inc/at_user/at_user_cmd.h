/**
  ******************************************************************************
  * @file    at_user_cmd.h
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#ifndef AT_USER_CMD_H
#define AT_USER_CMD_H

#ifdef __cplusplus
extern "C" {
#endif

bool at_user_cmd_regist(void);
void at_user_deinit(void);
void at_user_command_task_started(void);
void at_user_wake_before_report(void);
void at_user_sleep_changed(int method, bool sleeping);

#ifdef __cplusplus
}
#endif

#endif/* AT_USER_CMD_H */


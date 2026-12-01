/**
  ******************************************************************************
  * @file    at_main.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <limits.h>
#include <FreeRTOS.h>
#include <task.h>
#include "queue.h"

#include "at_main.h"
#include "at_core.h"
#include "at_config.h"
#include "at_pal.h"
#include "at_port.h"
#include "at_base_cmd.h"
#include "at_base_config.h"
#include "at_base_sysmsgfilter.h"
#ifdef CONFIG_ATMODULE_DRIVERS
#include "at_driver.h"
#endif
#include "at_base/at_fs.h"
#include "at_fs/at_fs_cmd.h"
#include "at_user_cmd.h"
#include "at_wifi_cmd.h"
#include "at_net_cmd.h"
#include "at_mqtt_cmd.h"
#include "at_http_cmd.h"
#ifdef CONFIG_ATMODULE_WEBSOCKET
#include "at_ws_cmd.h"
#endif
#include "at_through.h"
#if defined(CONFIG_BLUETOOTH_APP)
#include "at_ble_spp.h"
#endif
#include "at_ble_cmd.h"
#if defined(CONFIG_ATMODULE_BT_CLASSIC)
#include "at_bredr.h"
#endif
#if (defined CONFIG_LPAPP) && (defined CONFIG_ATMODULE_LP)
#include "at_pwr/at_pwr_cmd.h"
#endif

#if defined(CONFIG_ATMODULE_BASE) || (defined(CONFIG_AT_MDNS_ENABLE) && CONFIG_AT_MDNS_ENABLE) || \
    defined(CONFIG_ATMODULE_WEBSOCKET)
#define ATCMD_TASK_STACK_SIZE (2048)
#elif defined(CONFIG_BLUETOOTH_APP) || defined(CONFIG_ATMODULE_FULL_FEAT)
#define ATCMD_TASK_STACK_SIZE (896)
#else
#define ATCMD_TASK_STACK_SIZE (512)
#endif
#define ATCMD_TASK_PRIORITY 25

#if defined(CONFIG_ATMODULE_WORK_Q) && CONFIG_ATMODULE_WORK_Q
/* Static task stack and control block for at_workq_task */
#define AT_WORKQ_TASK_STACK_SIZE 384
static __attribute__((section(".wifi_ram."))) StackType_t at_workq_task_stack[AT_WORKQ_TASK_STACK_SIZE];
static QueueHandle_t g_work_queue;
static StaticTask_t at_workq_task_tcb;
#endif

uint64_t at_current_ms_get()
{
    uint64_t current_ms;
    TimeOut_t xCurrentTime = {0};
    vTaskSetTimeOutState(&xCurrentTime);
    current_ms = ( uint64_t ) ( xCurrentTime.xOverflowCount ) << ( sizeof( TickType_t ) * 8 );
    current_ms += xCurrentTime.xTimeOnEntering;
    current_ms = current_ms * portTICK_PERIOD_MS;
    return current_ms;
}

void at_response_result(uint32_t result_code)
{
    int sub_code = 0;

    if (!at) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized\r\n");
        return;
    }

    if (result_code > AT_RESULT_CODE_MAX) {
        sub_code = result_code >> 8;
        result_code &= 0x0f;
        at_cmd_syslog(AT_ERROR_NO(sub_code, 0x00));
    }

    if (AT_RESULT_CODE_OK == result_code)
        at_write_data((uint8_t *)AT_CMD_MSG_OK, strlen(AT_CMD_MSG_OK));
    else if (AT_RESULT_CODE_ERROR == result_code)
        at_write_data((uint8_t *)AT_CMD_MSG_ERROR, strlen(AT_CMD_MSG_ERROR));
    else if (AT_RESULT_CODE_FAIL == result_code)
        at_write_data((uint8_t *)AT_CMD_MSG_FAIL, strlen(AT_CMD_MSG_FAIL));
    else if (AT_RESULT_CODE_SEND_OK == result_code)
        at_write_data((uint8_t *)AT_CMD_MSG_SEND_OK, strlen(AT_CMD_MSG_SEND_OK));
    else if (AT_RESULT_CODE_SEND_FAIL == result_code)
        at_write_data((uint8_t *)AT_CMD_MSG_SEND_FAIL, strlen(AT_CMD_MSG_SEND_FAIL));
}

void at_write(const char *format , ...)
{
    va_list ap;
    char outbuf[256];
    int outstr_len = 0;

    if (!at) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized\r\n");
        return;
    }

    memset(outbuf, 0, sizeof(outbuf));
    va_start(ap, format);
    vsnprintf(outbuf, sizeof(outbuf), format, ap);
    va_end(ap);

    outstr_len = strlen(outbuf);
    at_write_data((uint8_t *)outbuf, outstr_len);
}

static void at_vresponse_string(const char *format, va_list args, bool filtered)
{
    va_list copy;
    char local[256];
    char *outbuf = local;
    size_t length;
    int formatted;

    if (!at || !format) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized or format is NULL\r\n");
        return;
    }

    va_copy(copy, args);
    formatted = vsnprintf(local, sizeof(local) - 2, format, copy);
    va_end(copy);
    if (formatted < 0 || formatted > INT_MAX - 2) {
        return;
    }
    length = formatted;
    if (length >= sizeof(local) - 2) {
        /* Preserve complete messages: regexes must see the original data. */
        outbuf = at_malloc(length + 3);
        if (!outbuf) {
            return;
        }
        va_copy(copy, args);
        vsnprintf(outbuf, length + 1, format, copy);
        va_end(copy);
    }

    if (length < 2 || memcmp(outbuf + length - 2, "\r\n", 2) != 0) {
        outbuf[length++] = '\r';
        outbuf[length++] = '\n';
    }
    if (filtered) {
        at_write_data((uint8_t *)outbuf, length);
    } else {
        at_write_data_without_filter((uint8_t *)outbuf, length);
    }
    if (outbuf != local) {
        at_free(outbuf);
    }
}

void at_report_string(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    at_vresponse_string(format, args, true);
    va_end(args);
}

void at_response_string(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    at_vresponse_string(format, args, false);
    va_end(args);
}

int at_register_function(at_func restore, at_func stop)
{
    if (!at) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized\r\n");
        return -1;
    }

    if (at->function_num < AT_CMD_MAX_FUNC) {
        at->function_ops[at->function_num].restore_func = restore;
        at->function_ops[at->function_num].stop_func = stop;
        at->function_num++;
        return 0;
    }
    else {
        AT_CMD_PRINTF("ERROR: register function failed\r\n");
        return -1;
    }
}

int at_set_work_mode(at_work_mode mode)
{
    at->incmd = mode;
    return 0;
}

at_work_mode at_get_work_mode(void)
{
    return at->incmd;
}

#if defined(CONFIG_ATMODULE_WORK_Q) && CONFIG_ATMODULE_WORK_Q

int at_workq_send(int id, struct at_workq *q, int timeout)
{

    if (!g_work_queue) {
        return 0;
    }
    q->eventid = id;

    return xQueueSend(g_work_queue, q, timeout);
}

int at_workq_dowork(int eventid, int timeout)
{
    int ret;
    struct at_workq work;

    if (!g_work_queue) {
        return -1;
    }

    xQueuePeek(g_work_queue, &work, timeout);
    if (work.eventid != eventid) {
        return 0;
    }
    ret = xQueueReceive(g_work_queue, &work, timeout);
    if ((ret == pdTRUE) && work.pfunc) {
        work.pfunc(work.eventid, work.arg);
    }
    return ret;
}

static void at_workq_task(void *pvParameters)
{
    int ret;
    struct at_workq work;

    g_work_queue = xQueueCreate(1, sizeof(struct at_workq));

    while (1) {
        ret = xQueueReceive(g_work_queue, &work, portMAX_DELAY);
        if ((ret == pdTRUE) && work.pfunc) {
            work.pfunc(work.eventid, work.arg);
        }
    }
}
#endif

static void at_main_task(void *pvParameters)
{
    int ret;
    int len = 0;
    at_work_mode cmd_mode = at->incmd;
    int recv_size = 0;
    uint8_t *buf = NULL;
    void *pirv;

    at_user_command_task_started();

    at_write_data((uint8_t *)AT_CMD_MSG_WEL, strlen(AT_CMD_MSG_WEL));
#if defined(CONFIG_BLUETOOTH_APP)
    at_ble_spp_restore();
#endif
    while(!at->exit) {
        if (cmd_mode != at->incmd) {
            if (at->incmd != AT_WORK_MODE_CMD) {
                at_through_enter();
                at_write_data((uint8_t *)AT_CMD_MSG_WAIT_DATA, strlen(AT_CMD_MSG_WAIT_DATA));
            }
            cmd_mode = at->incmd;
        }

        if (cmd_mode == AT_WORK_MODE_CMD) {
            ret  = at->device_ops.read_data((uint8_t *)(at->inbuf + len), AT_CMD_MAX_LEN - len);
            if (ret > 0) {
                len += ret;
                len = at_cmd_input((uint8_t *)at->inbuf, len);
            }
        }
        else {
            int remaining;

            recv_size = at_through_max_length();
            if (recv_size == 0) {
                at_write_data((uint8_t *)AT_CMD_MSG_SEND_OK, strlen(AT_CMD_MSG_SEND_OK));
                at_set_work_mode(AT_WORK_MODE_CMD);
                continue;
            }
            else if (recv_size < 0) {
                at_write_data((uint8_t *)AT_CMD_MSG_SEND_FAIL, strlen(AT_CMD_MSG_SEND_FAIL));
                at_set_work_mode(AT_WORK_MODE_CMD);
                continue;
            }

            if (at->device_ops.read_zero_copy) {
                recv_size = at->device_ops.read_zero_copy(&pirv, &buf);
            } else {
                recv_size = at->device_ops.read_data((uint8_t *)(at->inbuf), recv_size);
                buf = (uint8_t *)at->inbuf;
            }
            if (recv_size < 0) {
                recv_size = 0;
            }
#if defined(CONFIG_ATMODULE_BT_SPP)
            if (at_get_work_mode() == AT_WORK_MODE_CMD) {
                remaining = recv_size;
                ret = 0;
            } else
#endif
            {
                ret = at_through_input(buf, recv_size, &remaining);
            }
            len = 0;

            if (ret == AT_THROUGH_INPUT_EXIT) {
                at_through_exit();

                if (at_base_config->sysmsg_cfg.bit.quit_throughput_msg) {
                    at_write_data((uint8_t *)AT_CMD_MSG_QUIT_THROUGHPUT,
                                strlen(AT_CMD_MSG_QUIT_THROUGHPUT));
                }
            }
            else if (ret == -1 && cmd_mode != AT_WORK_MODE_THROUGHPUT) {
                printf("at_through_input fail, exit throughput mode %d\r\n", ret);
                at_set_work_mode(AT_WORK_MODE_CMD);
                if (at_base_config->sysmsg_cfg.bit.quit_throughput_msg)
                    at_write_data((uint8_t *)AT_CMD_MSG_QUIT_THROUGHPUT, strlen(AT_CMD_MSG_QUIT_THROUGHPUT));
            }
            else if (ret == -2) {
                printf("at_through_input fail, exit throughput mode %d\r\n", ret);
                at_write_data((uint8_t *)AT_CMD_MSG_SEND_CANCELLED, strlen(AT_CMD_MSG_SEND_CANCELLED));
                at_set_work_mode(AT_WORK_MODE_CMD);
            }
            if (remaining > 0) {
                cmd_mode = AT_WORK_MODE_CMD;
                len = at_cmd_input(buf, remaining);
                if (len > 0) {
                    memmove(at->inbuf, buf, len);
                }
            }
            if (recv_size > 0 && at->device_ops.read_buffer_release) {
                at->device_ops.read_buffer_release(pirv, buf, ret);
                buf = NULL;
            }
        }
    }

    vTaskDelete(NULL);
}

int at_module_init(void)
{
    int ret = -1;
    const at_device_ops *devops;
    static __attribute__((section(".wifi_ram."))) uint8_t at_through_buffer[(AT_THROUGH_MAX_LEN > AT_CMD_MAX_LEN) ? AT_THROUGH_MAX_LEN : AT_CMD_MAX_LEN];

    if (at) {
        AT_CMD_PRINTF( "ERROR: atcmd has been initialized\r\n");
        return -1;
    }

    at = (struct at_struct *)at_malloc(sizeof(struct at_struct));
    if (at == NULL) {
        return -1;
    }

    memset((void *)at, 0, sizeof(struct at_struct));
    devops = at_devops_get();
    if (!devops) {
        at_free(at);
        at = NULL;
        return -1;
    }
    at->initialized = 0;
    at->echo = 1;
    at->syslog = 0;
    at->exit = 0;
    at->incmd = AT_WORK_MODE_CMD;
    at->device_ops = *devops;
    at->inbuf = (char *)at_through_buffer;

    ret = at_factory_config_init();
    if (ret < 0) {
        AT_CMD_PRINTF("ERROR: init factory configuration failed\r\n");
        goto INIT_ERROR;
    }

    ret = at->device_ops.init_device();
    if (ret < 0) {
        AT_CMD_PRINTF("ERROR: init at cmd device failed, ret = %d\r\n", ret);
        goto INIT_ERROR;
    }
#ifdef CONFIG_ATMODULE_FS
    at_fs_init();
#endif

#ifdef CONFIG_ATMODULE_NETWORK
    /* register network AT command */
    at_net_cmd_regist();
#endif
    /* register base AT command */
    at_base_cmd_regist();
#ifdef CONFIG_ATMODULE_FS
    at_fs_cmd_register();
#endif

#ifdef CONFIG_ATMODULE_DRIVERS
    at_driver_register();
#endif

    at->syslog = at_base_config->sysmsg_cfg.syslog;

    /* register user AT command */
    at_user_cmd_regist();
    /* register wifi AT command */
    if (!at_wifi_cmd_regist()) {
        goto INIT_ERROR;
    }
#ifdef CONFIG_ATMODULE_MQTT
    /* register mqtt AT command */
    at_mqtt_cmd_regist();
#endif
#ifdef CONFIG_ATMODULE_HTTP
    /* register http AT command */
    at_http_cmd_regist();
#endif
#ifdef CONFIG_ATMODULE_WEBSOCKET
    if (at_ws_cmd_regist() != 0) {
        goto INIT_ERROR;
    }
#endif
#if defined(CONFIG_BLUETOOTH_APP) || defined(CONFIG_ATMODULE_BLUETOOTH)
    /* register ble AT command */
    at_ble_cmd_regist();
#endif
#if defined(CONFIG_ATMODULE_BT_CLASSIC)
    if (at_bredr_cmd_register()) {
        goto INIT_ERROR;
    }
#endif
#if (defined CONFIG_LPAPP) && (defined CONFIG_ATMODULE_LP)
    /* register pwr AT command */
    at_pwr_cmd_regist();
#endif

    ret = xTaskCreate(at_main_task, (char*)"at_main_task", ATCMD_TASK_STACK_SIZE, NULL, ATCMD_TASK_PRIORITY, NULL);
    if (ret != pdPASS) {
        AT_CMD_PRINTF( "ERROR: create at_main_task failed, ret = %d\r\n", ret);
        goto INIT_ERROR;
    }

#if defined(CONFIG_ATMODULE_WORK_Q) && CONFIG_ATMODULE_WORK_Q
    TaskHandle_t at_workq_task_handle = NULL;
    at_workq_task_handle = xTaskCreateStatic(at_workq_task, (char*)"at_workq",
                                            AT_WORKQ_TASK_STACK_SIZE, NULL, 15,
                                            at_workq_task_stack, &at_workq_task_tcb);
    if (at_workq_task_handle == NULL) {
        AT_CMD_PRINTF("ERROR: create at_workq_task failed\r\n");
        return -1;
    }
#endif
    at->initialized = 1;
    return 0;

INIT_ERROR:
#ifdef CONFIG_ATMODULE_DRIVERS
    at_driver_deinit();
#endif
    if (at) {
        at_free(at);
        at = NULL;
    }
    return -1;
}

int at_module_deinit(void)
{
    if (!at) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized\r\n");
        return -1;
    }

    at->exit = 1;

    /* wait at_main exit*/
    vTaskDelay(1000);
#ifdef CONFIG_ATMODULE_DRIVERS
    at_driver_deinit();
#endif

#ifdef CONFIG_ATMODULE_WEBSOCKET
    at_ws_stop();
#endif
    at_base_sysmsgfilter_reset();
    at_user_deinit();
    at->device_ops.deinit_device();
    at_free(at);
    at = NULL;
    return 0;
}

int at_module_func(char *cmd, int (*resp_func) (uint8_t *data, int len))
{
    int ret;
    void *func = NULL;

    if (!at) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized\r\n");
        return -1;
    }

    func = (void *)at->device_ops.write_data;//store atcmd write function
    at->device_ops.write_data = resp_func;
    ret = at_cmd_input((uint8_t *)cmd, strlen(cmd));
    at->device_ops.write_data = func;//recovery atcmd write function
    return ret;
}

int at_output_redirect_register(int (*f_output_redirect) (void))
{
    if (!at) {
        AT_CMD_PRINTF("ERROR: atcmd has not been initialized\r\n");
        return -1;
    }
    at->device_ops.f_output_redirect = f_output_redirect;
    return 0;
}

int at_output_is_redirect()
{
    if (at && at->device_ops.f_output_redirect) {
        return at->device_ops.f_output_redirect();
    }
    return 0;
}

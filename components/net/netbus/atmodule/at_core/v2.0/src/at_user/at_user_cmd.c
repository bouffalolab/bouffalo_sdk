/**
  ******************************************************************************
  * @file    at_user_cmd.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "at_main.h"
#include "at_core.h"

#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include "at_pal.h"
#include "at_user_cmd.h"
#include "at_port.h"
#include "bflb_gpio.h"
#include "event_groups.h"
#if defined(BL616)
#include "bl616_glb_gpio.h"
#endif

static uint8_t *user_ram;
static int user_ram_size;

static void at_user_ram_release(void)
{
    at_free(user_ram);
    user_ram = NULL;
    user_ram_size = 0;
}

static int at_query_cmd_userram(int argc, const char **argv)
{
    at_response_string("+USERRAM:%d\r\n", user_ram_size);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_userram(int argc, const char **argv)
{
    int op, size = 0, offset = 0;

    AT_CMD_PARSE_CHECKED_NUMBER(0, &op);
    if (op < 0 || op > 4) {
        return AT_RESULT_CODE_ERROR;
    }
    if (op == 0 || op == 4) {
        if (argc != 1 || !user_ram) {
            return AT_RESULT_CODE_ERROR;
        }
        if (op == 0) {
            at_user_ram_release();
        } else {
            memset(user_ram, 0, user_ram_size);
        }
        return AT_RESULT_CODE_OK;
    }
    if (argc < 2) {
        return AT_RESULT_CODE_ERROR;
    }
    AT_CMD_PARSE_CHECKED_NUMBER(1, &size);
    if (size <= 0) {
        return AT_RESULT_CODE_ERROR;
    }
    if (op == 1) {
        if (argc != 2 || user_ram) {
            return AT_RESULT_CODE_ERROR;
        }
        user_ram = at_calloc(1, size);
        if (!user_ram) {
            return AT_RESULT_CODE_ERROR;
        }
        user_ram_size = size;
        return AT_RESULT_CODE_OK;
    }
    if (argc == 3 && !at_arg_is_null(argv[2])) {
        AT_CMD_PARSE_CHECKED_NUMBER(2, &offset);
    }
    if (!user_ram || offset < 0 || offset > user_ram_size || size > user_ram_size - offset) {
        return AT_RESULT_CODE_ERROR;
    }
    if (op == 2) {
        at_response_result(AT_RESULT_CODE_OK);
        AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
        while (size > 0) {
            int received = AT_CMD_DATA_RECV(user_ram + offset, size);
            if (received <= 0 || received > size) {
                return AT_RESULT_CODE_ERROR;
            }
            offset += received;
            size -= received;
        }
        AT_CMD_RESPONSE("\r\nWRITE OK\r\n");
        return AT_RESULT_CODE_PROCESS_DONE;
    }

    while (size > 0) {
        int chunk = size > 1024 ? 1024 : size;
        at_write("+USERRAM:%d,", chunk);
        if (at_write_data_without_filter(user_ram + offset, chunk) != chunk) {
            return AT_RESULT_CODE_ERROR;
        }
        offset += chunk;
        size -= chunk;
    }
    return AT_RESULT_CODE_OK;
}

enum { WAKE_GPIO = 1, WAKE_UART = 2, MCU_AWAKE = 1 };
static struct {
    int mode, number, signal, delay_ms, method;
    struct bflb_device_s *gpio;
} wake;
static StaticEventGroup_t awake_storage;
static EventGroupHandle_t awake;
static StaticSemaphore_t signal_storage;
static SemaphoreHandle_t signal_lock;
static TaskHandle_t command_task;

void at_user_command_task_started(void)
{
    command_task = xTaskGetCurrentTaskHandle();
}

void at_user_sleep_changed(int method, bool sleeping)
{
    if (wake.method & method) {
        if (sleeping) {
            xEventGroupClearBits(awake, MCU_AWAKE);
        } else {
            xEventGroupSetBits(awake, MCU_AWAKE);
        }
    }
}

static void signal_gpio(bool active)
{
    if (active == (bool)wake.signal) {
        bflb_gpio_set(wake.gpio, wake.number);
    } else {
        bflb_gpio_reset(wake.gpio, wake.number);
    }
}

void at_user_wake_before_report(void)
{
    if (!wake.mode || xTaskGetCurrentTaskHandle() == command_task ||
        (xEventGroupGetBits(awake) & MCU_AWAKE)) {
        return;
    }
    xSemaphoreTake(signal_lock, portMAX_DELAY);
    if (wake.mode && !(xEventGroupGetBits(awake) & MCU_AWAKE)) {
        if (wake.mode == WAKE_GPIO) {
            signal_gpio(true);
        } else {
            uint8_t byte = wake.signal;
            at->device_ops.write_data(&byte, 1);
        }
        EventBits_t bits = xEventGroupWaitBits(awake, MCU_AWAKE, pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(wake.delay_ms));
        if (!(bits & MCU_AWAKE) && (wake.method & 4)) {
            xEventGroupSetBits(awake, MCU_AWAKE);
        }
        if (wake.mode == WAKE_GPIO) {
            signal_gpio(false);
        }
    }
    xSemaphoreGive(signal_lock);
}

static void disable_wake(void)
{
    if (wake.mode == WAKE_GPIO) {
        bflb_gpio_deinit(wake.gpio, wake.number);
    }
    memset(&wake, 0, sizeof(wake));
}

void at_user_deinit(void)
{
    at_user_ram_release();
    if (awake) {
        xEventGroupSetBits(awake, MCU_AWAKE);
        xSemaphoreTake(signal_lock, portMAX_DELAY);
        disable_wake();
        xSemaphoreGive(signal_lock);
    }
}

static int setup_wake(int argc, const char **argv)
{
    int enable, mode, number, signal, delay, method = 1;
    AT_CMD_PARSE_CHECKED_NUMBER(0, &enable);
    if (!(xEventGroupGetBits(awake) & MCU_AWAKE)) {
        return AT_RESULT_CODE_ERROR;
    }
    if (enable == 0 && argc == 1) {
        xSemaphoreTake(signal_lock, portMAX_DELAY);
        disable_wake();
        xSemaphoreGive(signal_lock);
        return AT_RESULT_CODE_OK;
    }
    if (enable != 1 || wake.mode || argc < 5) {
        return AT_RESULT_CODE_ERROR;
    }
    AT_CMD_PARSE_CHECKED_NUMBER(1, &mode);
    AT_CMD_PARSE_CHECKED_NUMBER(2, &number);
    AT_CMD_PARSE_CHECKED_NUMBER(3, &signal);
    AT_CMD_PARSE_CHECKED_NUMBER(4, &delay);
    if (argc == 6) {
        AT_CMD_PARSE_CHECKED_NUMBER(5, &method);
    }
    if (method < 0 || method > 7 || delay < 0 || delay > 60000 || signal < 0) {
        return AT_RESULT_CODE_ERROR;
    }
    struct bflb_device_s *gpio = NULL;
    if (mode == WAKE_GPIO) {
        gpio = bflb_device_get_by_name("gpio");
        if (!gpio || number < 0 || number >= GPIO_PIN_MAX || signal > 1 ||
#if defined(BL616)
            GLB_GPIO_Pad_LeadOut_Sts(number) == RESET ||
#endif
            bflb_gpio_feature_control(gpio, GPIO_CMD_GET_GPIO_FUN, number) != GPIO_FUNC_GPIO) {
            return AT_RESULT_CODE_ERROR;
        }
    } else if (mode == WAKE_UART) {
#ifdef CONFIG_ATMODULE_UART
        if (number != 1 || signal > 255 || !at_port_is_uart1()) {
            return AT_RESULT_CODE_ERROR;
        }
#else
        return AT_RESULT_CODE_ERROR;
#endif
    } else {
        return AT_RESULT_CODE_ERROR;
    }
    wake.number = number;
    wake.signal = signal;
    wake.gpio = gpio;
    wake.delay_ms = delay;
    wake.method = method;
    if (gpio) {
        signal_gpio(false);
        bflb_gpio_init(gpio, number, GPIO_OUTPUT | GPIO_FLOAT | GPIO_DRV_1);
    }
    wake.mode = mode;
    return AT_RESULT_CODE_OK;
}

static int setup_mcu_sleep(int argc, const char **argv)
{
    int state;
    AT_CMD_PARSE_CHECKED_NUMBER(0, &state);
    if (!wake.mode || (state != 0 && state != 1)) {
        return AT_RESULT_CODE_ERROR;
    }
    at_response_result(AT_RESULT_CODE_OK);
    at_user_sleep_changed(1, state != 0);
    return AT_RESULT_CODE_PROCESS_DONE;
}

static int query_docs(int argc, const char **argv)
{
    const char *base = "https://github.com/bouffalolab/bouffalo_sdk/blob/master/components/net/netbus/atmodule/docs";
    const char *manual = "samples/atmoudle/v2.0/atmodule.rst";
    at_response_string("+USERDOCS:\"%s/en/%s\"", base, manual);
    at_response_string("+USERDOCS:\"%s/zh/%s\"", base, manual);
    return AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_user_cmd[] = {
    {"+USERWKMCUCFG", NULL, setup_wake, NULL, 1, 6},
    {"+USERMCUSLEEP", NULL, setup_mcu_sleep, NULL, 1, 1},
    {"+USERDOCS", query_docs, NULL, NULL, 0, 0},
    {"+USERRAM", at_query_cmd_userram, at_setup_cmd_userram, NULL, 1, 3},
    {NULL, NULL, NULL, NULL, 0, 0},
};

bool at_user_cmd_regist(void)
{
    awake = xEventGroupCreateStatic(&awake_storage);
    xEventGroupSetBits(awake, MCU_AWAKE);
    signal_lock = xSemaphoreCreateMutexStatic(&signal_storage);
    return at_cmd_register(at_user_cmd, sizeof(at_user_cmd) / sizeof(at_user_cmd[0])) == 0;
}

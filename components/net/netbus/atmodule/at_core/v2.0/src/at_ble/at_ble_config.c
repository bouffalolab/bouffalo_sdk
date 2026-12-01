/**
  ******************************************************************************
  * @file    at_ble_config.c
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
//#ifdef EASYFLASH_ENABLE
#include "lfs_kv.h"
//#endif
//#include <wifi_mgmr_ext.h>
#include "at_config.h"
#include "at_ble_config.h"
#include "bluetooth.h"
#include "at_pal.h"
#include "at_utils_crypto.h"

ble_config *at_ble_config = NULL;

int at_ble_config_init(void)
{
    at_ble_config = (ble_config *)at_malloc(sizeof(ble_config));
    if (at_ble_config == NULL) {
        AT_CMD_PRINTF("Failed to allocate memory for at_ble_config\r\n");
        return -1;
    }

    memset(at_ble_config, 0, sizeof(ble_config));
    at_ble_config->work_role = BLE_DISABLE;
    size_t value_len __attribute__((unused)) = 0;

    if (!at_config_read(AT_CONFIG_KEY_BLE_NAME, &at_ble_config->ble_name, sizeof(at_ble_config->ble_name))) {
        AT_CMD_PRINTF("BLE name config read failed, using default\r\n");
        strlcpy(at_ble_config->ble_name, "BFLB-AT", sizeof(at_ble_config->ble_name));
        bt_set_name(at_ble_config->ble_name);
    }
    if (!at_config_read(AT_CONFIG_KEY_BLE_AES_IV, &at_ble_config->aes_iv, sizeof(at_ble_config->aes_iv))) {
        AT_CMD_PRINTF("BLE AES config read failed, using default\r\n");
        at_ble_config->aes_enable = 0;
    }
    else
        at_ble_config->aes_enable = 1;

    bt_set_name(at_ble_config->ble_name);

    at_ble_config->adv_param.adv_int_min = 0x20;
    at_ble_config->adv_param.adv_int_max = 0x40;
    at_ble_config->adv_param.adv_type = 0;
    at_ble_config->adv_param.channel_map = 0x07;
    strlcpy(at_ble_config->adv_data_ex.name, "ESP-AT", sizeof(at_ble_config->adv_data_ex.name));

    at_ble_config->scan_param.scan_type = 1;
    at_ble_config->scan_param.own_addr_type = 0;
    at_ble_config->scan_param.filter_policy = 0;
    at_ble_config->scan_param.scan_interval = 40;
    at_ble_config->scan_param.scan_window = 40;

    at_ble_config->use_static_random_addr = false;
    at_ble_config->ble_sec_param = 0x03;
    at_ble_config->ble_sec_lvl = 1;
    at_ble_config->ble_bond_enable = true;
    #if defined(CONFIG_BT_BAS_SERVER)
    at_ble_config->ble_bas_init=0;
    #endif
    #if defined(CONFIG_BT_IAS_SERVER)
    at_ble_config->ble_ias_init=0;
    #endif
    #if defined(CONFIG_BT_DIS_SERVER)
    at_ble_config->ble_dis_init=0;
    #endif
    return 0;
}


int at_ble_config_save(const char *key)
{
    if (!at_ble_config || !key) {
        AT_CMD_PRINTF("Invalid arguments to at_ble_config_save\r\n");
        return -1;
    }
    if (strcmp(key, AT_CONFIG_KEY_BLE_NAME) == 0)
    {
        return at_config_write(key, &at_ble_config->ble_name, sizeof(at_ble_config->ble_name));
    }
    else
        return -1;
}

int at_ble_generate_aes_iv(void)
{
    if (!at_ble_config ) {
        AT_CMD_PRINTF("Invalid arguments to at_ble_generate_aes_iv\r\n");
        return -1;
    }

    if (!at_config_read(AT_CONFIG_KEY_BLE_AES_IV, &at_ble_config->aes_iv, sizeof(at_ble_config->aes_iv)))
    {
        memset(&at_ble_config->aes_iv,0, sizeof(at_ble_config->aes_iv));
        at_utils_crypto_get_random_iv(at_ble_config->aes_iv);

        if(at_config_write(AT_CONFIG_KEY_BLE_AES_IV, &at_ble_config->aes_iv, sizeof(at_ble_config->aes_iv)))
        {
            at_ble_config->aes_enable = 1;
            if(at_utils_crypto_aes_key_init() !=0)
            {
                lfs_kv_del(AT_CONFIG_KEY_BLE_AES_IV);
                return -1;
            }
            return 0;
        }
        else
        {
            return -1;
        }


    }
    else
        return -1;
}

int at_ble_config_default(void)
{
    if (at_ble_config == NULL) {
        AT_CMD_PRINTF("at_ble_config is NULL in at_ble_config_default\r\n");
        return -1;
    }
    lfs_kv_del(AT_CONFIG_KEY_BLE_NAME);
    memset(at_ble_config, 0, sizeof(ble_config));
    at_ble_config->work_role = BLE_DISABLE;
    strlcpy(at_ble_config->ble_name, "BFLB-AT", sizeof(at_ble_config->ble_name));
    bt_set_name(at_ble_config->ble_name);
    at_ble_config->adv_param.adv_int_min = 0x20;
    at_ble_config->adv_param.adv_int_max = 0x40;
    at_ble_config->adv_param.adv_type = 0;
    at_ble_config->adv_param.channel_map = 0x07;
    strlcpy(at_ble_config->adv_data_ex.name, "ESP-AT", sizeof(at_ble_config->adv_data_ex.name));
    at_ble_config->scan_param.scan_type = 1;
    at_ble_config->scan_param.own_addr_type = 0;
    at_ble_config->scan_param.filter_policy = 0;
    at_ble_config->scan_param.scan_interval = 40;
    at_ble_config->scan_param.scan_window = 40;
    at_ble_config->ble_sec_param = 0x03;
    at_ble_config->ble_sec_lvl = 1;
    at_ble_config->ble_bond_enable = true;
    at_ble_config->use_static_random_addr = false;
    #if defined(CONFIG_BT_BAS_SERVER)
    at_ble_config->ble_bas_init=0;
    #endif
    #if defined(CONFIG_BT_IAS_SERVER)
    at_ble_config->ble_ias_init=0;
    #endif
    #if defined(CONFIG_BT_DIS_SERVER)
    at_ble_config->ble_dis_init=0;
    #endif
    return 0;
}

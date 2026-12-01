/**
  ******************************************************************************
  * @file    at_ble_cmd.c
  * @version V1.0
  * @date
  * @brief   This file is part of AT command framework
  ******************************************************************************
  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include "at_main.h"
#include "at_core.h"

//////////////////////////////////
#include <FreeRTOS.h>
#include <timers.h>
#include <semphr.h>
#include "utils_hex.h"

#include "at_main.h"
#include "at_core.h"
#include "at_ble_config.h"
#include "at_ble_main.h"
#include "at_ble_spp.h"
#if defined(CONFIG_ATMODULE_BLUFI)
#include "at_ble_blufi.h"
#endif
#if defined(CONFIG_ATMODULE_BLE_OTA)
#include "at_ble_ota.h"
#endif
#if defined(CONFIG_ATMODULE_BLE_HID)
#include "conn.h"
#include "hogp.h"
#include "at_ble_hid.h"
#endif
#include "at_pal.h"
#ifdef CONFIG_ATMODULE_NETWORK
#include "at_net_config.h"
#endif
#if defined(CONFIG_BLE_HOST_CHECK)
#include <bt_errno.h>
#endif
#define AT_BLE_CMD_PRINTF printf
#define AT_BLE_SCAN_DEBUG_OUTPUT 0

/* BLE AT Command Constants */
#define BLE_AT_FORMAT_MAX_LEN          64      /* Maximum length for AT command format string */
#define BLE_AT_HEX_STRING_MAX_LEN      62      /* Maximum HEX string length for 31-byte data */
#define BLE_DATA_TX_TIME_1M_MAX_US     2120

static int get_mac_from_string(const char *string, uint8_t mac[6])
{
    if (string == NULL || strlen(string) != 17) {
        return -1;
    }

    if (string[2] != ':' || string[5] != ':' || 
        string[8] != ':' || string[11] != ':' || 
        string[14] != ':') {
        return -1;
    }

    uint8_t hex_str[13]; 
    int j = 0;

    for (int i = 0; i < 17; i++) {
    
        if (i % 3 == 2) {
            continue;
        }

        uint8_t c = string[i];
        if (!isxdigit(c)) {
            return -1;
        }

        hex_str[j++] = c;
    }
    hex_str[12] = '\0'; 

    if (utils_hex2bin((const char *)hex_str, 12, mac, 6) != 6) {
        return -1;
    }

    return 0; 
}
static int is_valid_uuid_string(const char *uuid_str)
{
    size_t len = strlen(uuid_str);

    if(len!=4 && len!=32)
        return 1;
    for(size_t i=0;i<len;i++)
    {
        if(!isxdigit((unsigned char)uuid_str[i]))
            return 1;
    }
    
    return 0;
}

static void hex_to_string(uint8_t *hex, int hex_len, char *string, int string_len)
{
    const char hex_table[] = "0123456789abcdef";
    int i;

    /* Check if buffer is large enough: each hex byte needs 2 chars + null terminator */
    if (string_len < hex_len * 2 + 1) {
        return;
    }

    for (i = 0; i < hex_len; i++) {
        string[i * 2]     = hex_table[hex[i] >> 4];
        string[i * 2 + 1] = hex_table[hex[i] & 0x0F];
    }
    string[hex_len * 2] = '\0';
}

static int at_query_cmd_ble_init(int argc, const char **argv)
{
    at_report_string("+BLEINIT:%d\r\n", at_ble_config->work_role);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_init(int argc, const char **argv)
{
    int role = 0;

    AT_CMD_PARSE_NUMBER(0, &role);

    if (role != BLE_SERVER && role != BLE_CLIENT && role != BLE_DUALMODE&&role != BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (at_ble_init(role) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_ble_config->work_role = role;

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_addr(int argc, const char **argv)
{
    uint8_t addr[6];
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    at_ble_get_public_addr(addr);
    at_report_string("+BLEADDR:\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
            addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_addr(int argc, const char **argv)
{
    int type;
    char address[18];
    uint8_t mac[6];

    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (argc == 1 && argv[0][0] == '"') {
        AT_CMD_PARSE_STRING(0, address, sizeof(address));
        if (get_mac_from_string(address, mac) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        return at_ble_set_public_addr(mac) ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
    }

    AT_CMD_PARSE_NUMBER(0, &type);
    if ((type != 0 && type != 1) || (type == 0 && argc != 1)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (argc == 2) {
        AT_CMD_PARSE_STRING(1, address, sizeof(address));
        if (get_mac_from_string(address, mac) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    return at_ble_select_addr(type, argc == 2 ? mac : NULL) ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_static_addr(int argc, const char **argv)
{
    bt_addr_le_t addr;

    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if (at_ble_get_static_addr(&addr) != 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);

    at_report_string("+BLESTATICADDR:\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n",
            addr.a.val[5], addr.a.val[4], addr.a.val[3],
            addr.a.val[2], addr.a.val[1], addr.a.val[0]);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_static_addr(int argc, const char **argv)
{
	char addr_string[18];
	uint8_t addr_bytes[6];
	bt_addr_le_t addr;

	AT_CMD_PARSE_STRING(0, addr_string, sizeof(addr_string));

	if (get_mac_from_string(addr_string, addr_bytes) != 0)
		return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

	if (at_ble_config->work_role == BLE_DISABLE)
		return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

	if ((addr_bytes[0] & 0xC0) != 0xC0) {
		AT_BLE_CMD_PRINTF("Invalid static random address\r\n");
		return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
	}

	addr.type = BT_ADDR_LE_RANDOM;
	addr.a.val[0] = addr_bytes[5];
	addr.a.val[1] = addr_bytes[4];
	addr.a.val[2] = addr_bytes[3];
	addr.a.val[3] = addr_bytes[2];
	addr.a.val[4] = addr_bytes[1];
	addr.a.val[5] = addr_bytes[0];

	if (at_ble_set_static_addr(&addr) != 0)
		return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);

	return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_name(int argc, const char **argv)
{
    at_report_string("+BLENAME:%s\r\n", at_ble_config->ble_name);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_name(int argc, const char **argv)
{
    char ble_name[29+1]={0};

    AT_CMD_PARSE_STRING(0, ble_name, sizeof(ble_name));
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(strlen(ble_name) <=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    strlcpy(at_ble_config->ble_name, ble_name, sizeof(at_ble_config->ble_name));
    if(bt_set_name(at_ble_config->ble_name))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    if (at->store)
        at_ble_config_save(AT_CONFIG_KEY_BLE_NAME);
    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_ATMODULE_BLE_OTA)
static char ble_ota_name[AT_BLE_OTA_NAME_MAX + 1] = "BFLB-OTA";

static int at_query_cmd_ble_ota(int argc, const char **argv)
{
    at_report_string("+BLEOTA:%d\r\n", at_ble_ota_active());
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_ota(int argc, const char **argv)
{
    int enable;

    AT_CMD_PARSE_NUMBER(0, &enable);
    if (enable != 0 && enable != 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    int ret = enable ? at_ble_ota_start(ble_ota_name) : at_ble_ota_stop();
    return ret == 0 ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}

static int at_query_cmd_ble_ota_name(int argc, const char **argv)
{
    at_report_string("+BLEOTANAME:%s\r\n", ble_ota_name);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_ota_name(int argc, const char **argv)
{
    char name[sizeof(ble_ota_name)];

    AT_CMD_PARSE_STRING(0, name, sizeof(name));
    if (!name[0]) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    strcpy(ble_ota_name, name);
    return AT_RESULT_CODE_OK;
}
#endif

#if defined(CONFIG_ATMODULE_BLUFI)
static char blufi_name[AT_BLUFI_NAME_MAX + 1] = "BLUFI_DEVICE";

static int at_query_cmd_blufi(int argc, const char **argv)
{
    at_report_string("+BLUFI:%d\r\n", at_ble_blufi_active());
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_blufi(int argc, const char **argv)
{
    int option;
    int auth_floor = 0;

    AT_CMD_PARSE_NUMBER(0, &option);
    if (option < 0 || option > 1 || (!option && argc != 1)) {
        return AT_RESULT_CODE_ERROR;
    }
    if (argc == 2) {
        AT_CMD_PARSE_NUMBER(1, &auth_floor);
        if (auth_floor < 0 || auth_floor > 15) {
            return AT_RESULT_CODE_ERROR;
        }
    }

    int ret = option ? at_ble_blufi_start(auth_floor, blufi_name) : at_ble_blufi_stop();
    return ret == 0 ? AT_RESULT_CODE_OK : AT_RESULT_CODE_ERROR;
}

static int at_query_cmd_blufi_name(int argc, const char **argv)
{
    at_report_string("+BLUFINAME:%s\r\n", blufi_name);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_blufi_name(int argc, const char **argv)
{
    char name[sizeof(blufi_name)];

    AT_CMD_PARSE_STRING(0, name, sizeof(name));
    if (!name[0]) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    strcpy(blufi_name, name);
    return AT_RESULT_CODE_OK;
}
#endif

static int at_query_cmd_ble_scan_param(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    at_report_string("+BLESCANPARAM:%d,%d,%d,%d,%d\r\n",
            at_ble_config->scan_param.scan_type,
            at_ble_config->scan_param.own_addr_type,
            at_ble_config->scan_param.filter_policy,
            at_ble_config->scan_param.scan_interval,
            at_ble_config->scan_param.scan_window);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_scan_param(int argc, const char **argv)
{
    int scan_type = 0;
    int own_addr_type = 0;
    int filter_policy = 0;
    int scan_interval = 0;
    int scan_window = 0;

    AT_CMD_PARSE_NUMBER(0, &scan_type);
    AT_CMD_PARSE_NUMBER(1, &own_addr_type);
    AT_CMD_PARSE_NUMBER(2, &filter_policy);
    AT_CMD_PARSE_NUMBER(3, &scan_interval);
    AT_CMD_PARSE_NUMBER(4, &scan_window);
    if (at_ble_config->work_role != BLE_CLIENT && at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if (scan_type != 0 && scan_type != 1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (own_addr_type != 0 && own_addr_type != 1 && own_addr_type != 2 && own_addr_type != 3)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (filter_policy != 0 && filter_policy != 1 && filter_policy != 2 && filter_policy != 3)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (scan_interval < 0x4 || scan_interval > 0x4000)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (scan_window < 0x4 || scan_window > 0x4000)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (scan_window > scan_interval)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    at_ble_config->scan_param.scan_type = scan_type;
    at_ble_config->scan_param.own_addr_type = own_addr_type;
    at_ble_config->scan_param.filter_policy = filter_policy;
    at_ble_config->scan_param.scan_interval = scan_interval;
    at_ble_config->scan_param.scan_window = scan_window;

    return AT_RESULT_CODE_OK;
}

static int at_ble_scan_callback(uint8_t addr_type, uint8_t *addr, int8_t rssi, uint8_t evtype, uint8_t *data, int len)
{
    char ble_scan_result[200] = {0};
    char scan_data[65] = {0};
    char *adv_data = "";
    char *scan_rsp_data = "";

    hex_to_string(data, len, scan_data, sizeof(scan_data));
    if (evtype == 0x00 || evtype == 0x01 || evtype == 0x02 || evtype == 0x03) {
        adv_data = scan_data; // adv
    } else if (evtype == 0x04)  {
        scan_rsp_data = scan_data; //scan rsp
    }

    snprintf(ble_scan_result, sizeof(ble_scan_result), "+BLESCAN:\"%02x:%02x:%02x:%02x:%02x:%02x\",%d,%s,%s,%d\r\n",
            addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
            rssi,
            adv_data,
            scan_rsp_data,
            addr_type);
    AT_CMD_RESPONSE(ble_scan_result);
    #if AT_BLE_SCAN_DEBUG_OUTPUT
    AT_BLE_CMD_PRINTF(ble_scan_result);
    #endif
    return 0;
}

static int at_setup_cmd_ble_scan(int argc, const char **argv)
{
    int enable = 0;
    int duration = 0;
    int type;
    struct ble_scan_filter filter = { 0 };

    AT_CMD_PARSE_NUMBER(0, &enable);
    if (argc > 1 && !at_arg_is_null(argv[1])) {
        AT_CMD_PARSE_NUMBER(1, &duration);
    }

    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if ((enable != 0 && enable != 1) || duration < 0 || (enable == 0 && argc != 1) || argc == 3)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (argc >= 4) {
        AT_CMD_PARSE_NUMBER(2, &type);
        if (type < BLE_SCAN_FILTER_MAC || type > BLE_SCAN_FILTER_RSSI) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        filter.type = type;
        if (type == BLE_SCAN_FILTER_RSSI) {
            int rssi;
            AT_CMD_PARSE_NUMBER(3, &rssi);
            if (rssi < INT8_MIN || rssi > INT8_MAX) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            filter.min_rssi = rssi;
        } else {
            char parameter[33];
            AT_CMD_PARSE_STRING(3, parameter, sizeof(parameter));
            size_t len = strlen(parameter);
            if (!len) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (type == BLE_SCAN_FILTER_MAC) {
                if (len > 17 || (len + 1) % 3) {
                    return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
                }
                for (size_t i = 0; i < len; i += 3) {
                    if ((i && parameter[i - 1] != ':') ||
                        utils_hex2bin(parameter + i, 2, &filter.data[filter.len], 1) != 1) {
                        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
                    }
                    filter.len++;
                }
            } else if (type == BLE_SCAN_FILTER_UUID) {
                if (len != 4 && len != 8 && len != 32) {
                    return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
                }
                filter.len = len / 2;
                for (size_t i = 0; i < filter.len; i++) {
                    if (utils_hex2bin(parameter + len - 2 * (i + 1), 2, &filter.data[i], 1) != 1) {
                        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
                    }
                }
            } else {
                if (len > sizeof(filter.data)) {
                    return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
                }
                memcpy(filter.data, parameter, len);
                filter.len = len;
            }
        }
        if (argc == 5) {
            int duplicates;
            AT_CMD_PARSE_NUMBER(4, &duplicates);
            if (duplicates != 0 && duplicates != 1) {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            filter.duplicates = duplicates == 1;
        }
    }

    int err = enable ? at_ble_scan_start(at_ble_scan_callback, duration, &filter) : at_ble_scan_stop();
    if (err != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_scan_rsp_data(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    char scan_rsp_data[62 + 1] = {0};

    AT_CMD_PARSE_STRING(0, scan_rsp_data, sizeof(scan_rsp_data));
    if (strlen(scan_rsp_data) <= 0||strlen(scan_rsp_data)%2!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    /* Validate input length against BLE spec limit (31 bytes = 62 hex chars) */
    if (strlen(scan_rsp_data) > BLE_AT_HEX_STRING_MAX_LEN) {
        AT_BLE_CMD_PRINTF("Scan rsp data too long: max 62 hex chars (31 bytes)\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_ble_config->scan_rsp_data.len = utils_hex2bin(scan_rsp_data, strlen(scan_rsp_data), at_ble_config->scan_rsp_data.data, sizeof(at_ble_config->scan_rsp_data.data));
    if(at_ble_config->scan_rsp_data.len != (strlen(scan_rsp_data)/2))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_adv_param(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    const ble_adv_param *cfg = &at_ble_config->adv_param;
    at_report_string("+BLEADVPARAM:%u,%u,%u,%u,%u,%u,%u,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n", cfg->adv_int_min,
                     cfg->adv_int_max, cfg->adv_type, cfg->own_addr_type, cfg->channel_map, cfg->adv_filter_policy,
                     cfg->peer_addr_type, cfg->peer_addr[0], cfg->peer_addr[1], cfg->peer_addr[2], cfg->peer_addr[3],
                     cfg->peer_addr[4], cfg->peer_addr[5]);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_adv_param(int argc, const char **argv)
{
    int adv_int_min = 0;
    int adv_int_max = 0;
    int adv_type = 0;
    int channel_map = 0;
    int own_addr_type = at_ble_config->use_static_random_addr ? 1 : 0;
    int filter_policy = 0;
    int peer_addr_type = 0;
    char peer_address[18];
    uint8_t peer_addr[6] = { 0 };
    int has_peer_address = 0;
    int has_peer_type = 0;
    int has_filter = 0;
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &adv_int_min);
    AT_CMD_PARSE_NUMBER(1, &adv_int_max);
    AT_CMD_PARSE_NUMBER(2, &adv_type);
    if (argc == 4) {
        /* The legacy four-argument form uses a different advertising type numbering. */
        AT_CMD_PARSE_NUMBER(3, &channel_map);
        if (adv_type < 0 || adv_type > 2) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        if (adv_type) {
            adv_type++;
        }
    } else {
        AT_CMD_PARSE_NUMBER(3, &own_addr_type);
        AT_CMD_PARSE_NUMBER(4, &channel_map);
        AT_CMD_PARSE_OPT_NUMBER(5, &filter_policy, has_filter);
        AT_CMD_PARSE_OPT_NUMBER(6, &peer_addr_type, has_peer_type);
        AT_CMD_PARSE_OPT_STRING(7, peer_address, sizeof(peer_address), has_peer_address);
    }

    if (adv_int_min < 0x0020 || adv_int_min > 0x4000)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (adv_int_max < 0x0020 || adv_int_max > 0x4000)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (adv_int_min > adv_int_max)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (adv_type < 0 || adv_type > 4 || own_addr_type < 0 || own_addr_type > 1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (channel_map < 1 || channel_map > 7 || (has_filter && (filter_policy < 0 || filter_policy > 3)))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if ((has_peer_type && (peer_addr_type < 0 || peer_addr_type > 1)) ||
        (has_peer_address && get_mac_from_string(peer_address, peer_addr) != 0) ||
        ((adv_type == 1 || adv_type == 4) && !has_peer_address)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_ble_config->adv_param.adv_int_min = adv_int_min;
    at_ble_config->adv_param.adv_int_max = adv_int_max;
    at_ble_config->adv_param.adv_type = adv_type;
    at_ble_config->adv_param.own_addr_type = own_addr_type;
    at_ble_config->adv_param.channel_map = channel_map;
    at_ble_config->adv_param.adv_filter_policy = filter_policy;
    at_ble_config->adv_param.peer_addr_type = peer_addr_type;
    memcpy(at_ble_config->adv_param.peer_addr, peer_addr, sizeof(peer_addr));

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_adv_data(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    char adv_data[62 + 1] = {0};

    AT_CMD_PARSE_STRING(0, adv_data, sizeof(adv_data));
    if (strlen(adv_data) <= 0 || strlen(adv_data)%2!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    /* Validate input length against BLE spec limit (31 bytes = 62 hex chars) */
    if (strlen(adv_data) > BLE_AT_HEX_STRING_MAX_LEN) {
        AT_BLE_CMD_PRINTF("Adv data too long: max 62 hex chars (31 bytes)\r\n");
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    at_ble_config->adv_data.len = utils_hex2bin(adv_data, strlen(adv_data), at_ble_config->adv_data.data, sizeof(at_ble_config->adv_data.data));
    if(at_ble_config->adv_data.len != (strlen(adv_data)/2))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    return AT_RESULT_CODE_OK;
}

static void ble_adv_append(ble_adv_data *ad, uint8_t type, const void *data, size_t len)
{
    size_t remaining = sizeof(ad->data) - ad->len;
    if (!len || remaining <= 2) {
        return;
    }
    if (len > remaining - 2) {
        len = remaining - 2;
        if (type == BT_DATA_NAME_COMPLETE) {
            type = BT_DATA_NAME_SHORTENED;
        }
    }
    ad->data[ad->len++] = len + 1;
    ad->data[ad->len++] = type;
    memcpy(ad->data + ad->len, data, len);
    ad->len += len;
}

static int at_query_cmd_ble_adv_data_ex(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER && at_ble_config->work_role != BLE_DUALMODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    const ble_adv_data_ex *cfg = &at_ble_config->adv_data_ex;
    at_report_string("+BLEADVDATAEX:\"%s\",\"%s\",\"%s\",%u\r\n", cfg->name, cfg->uuid, cfg->manufacturer,
                     cfg->include_power);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_adv_data_ex(int argc, const char **argv)
{
    ble_adv_data_ex cfg = { 0 };
    ble_adv_data ad = { 0 };
    uint8_t uuid[16];
    uint8_t manufacturer[31];
    int include_power;

    if (at_ble_config->work_role != BLE_SERVER && at_ble_config->work_role != BLE_DUALMODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    AT_CMD_PARSE_STRING(0, cfg.name, sizeof(cfg.name));
    AT_CMD_PARSE_STRING(1, cfg.uuid, sizeof(cfg.uuid));
    AT_CMD_PARSE_STRING(2, cfg.manufacturer, sizeof(cfg.manufacturer));
    AT_CMD_PARSE_NUMBER(3, &include_power);
    size_t uuid_len = strlen(cfg.uuid) / 2;
    size_t manufacturer_len = strlen(cfg.manufacturer) / 2;
    if ((strlen(cfg.uuid) != 0 && strlen(cfg.uuid) != 4 && strlen(cfg.uuid) != 8 && strlen(cfg.uuid) != 32) ||
        strlen(cfg.manufacturer) % 2 || (include_power != 0 && include_power != 1)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    cfg.include_power = include_power;
    for (size_t i = 0; i < uuid_len; i++) {
        if (utils_hex2bin(cfg.uuid + 2 * (uuid_len - i - 1), 2, &uuid[i], 1) != 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    if (manufacturer_len &&
        utils_hex2bin(cfg.manufacturer, 2 * manufacturer_len, manufacturer, sizeof(manufacturer)) != manufacturer_len) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    uint8_t flags = BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR;
    int8_t power = at_ble_get_tx_power();
    uint8_t uuid_type = uuid_len == 2 ? BT_DATA_UUID16_ALL : uuid_len == 4 ? BT_DATA_UUID32_ALL : BT_DATA_UUID128_ALL;
    ble_adv_append(&ad, BT_DATA_FLAGS, &flags, sizeof(flags));
    ble_adv_append(&ad, BT_DATA_NAME_COMPLETE, cfg.name, strlen(cfg.name));
    if (uuid_len && uuid_len + 2 <= sizeof(ad.data) - ad.len) {
        ble_adv_append(&ad, uuid_type, uuid, uuid_len);
    }
    ble_adv_append(&ad, BT_DATA_MANUFACTURER_DATA, manufacturer, manufacturer_len);
    if (cfg.include_power) {
        ble_adv_append(&ad, BT_DATA_TX_POWER, &power, sizeof(power));
    }

    bool was_advertising = at_ble_adv_is_active();
    if (was_advertising && at_ble_adv_stop() != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    ble_adv_data old_ad = at_ble_config->adv_data;
    uint8_t old_type = at_ble_config->adv_param.adv_type;
    at_ble_config->adv_data = ad;
    at_ble_config->adv_param.adv_type = 0;
    if (at_ble_adv_start() != 0) {
        at_ble_config->adv_data = old_ad;
        at_ble_config->adv_param.adv_type = old_type;
        if (was_advertising) {
            at_ble_adv_start();
        }
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    at_ble_config->adv_data_ex = cfg;
    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_ble_adv_start(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if (at_ble_adv_start() != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_ble_adv_stop(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if (at_ble_adv_stop() != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_conn(int argc, const char **argv)
{

    int i;
    uint8_t addr[6];
    int conn_num = 0;

    for (i = 0; i < BLE_CONN_MAX_NUM; i++) {
        if (at_ble_conn_get_addr(i, addr)) {
            at_report_string("+BLECONN:%d,\"%02x:%02x:%02x:%02x:%02x:%02x\"\r\n", i, addr[5], addr[4], addr[3], addr[2],
                             addr[1], addr[0]);
            conn_num++;
        }
    }

    if (conn_num == 0 && at_ble_config->work_role != BLE_DISABLE) {
        at_report_string("+BLECONN:\r\n");
    }
    
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_conn(int argc, const char **argv)
{
    int conn_index = 0;
    char addr_string[18];
    uint8_t remote_address[6];
    int addr_type_valid = 0, addr_type = 0;
    int timeout_valid = 0, timeout = 5;

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_STRING(1, addr_string, sizeof(addr_string));
    AT_CMD_PARSE_OPT_NUMBER(2, &addr_type, addr_type_valid);
    AT_CMD_PARSE_OPT_NUMBER(3, &timeout, timeout_valid);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (get_mac_from_string(addr_string, remote_address) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (addr_type_valid) {
        if (addr_type != 0 && addr_type != 1)
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (timeout_valid) {
        if (timeout < 3 || timeout > 30)
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    int result = at_ble_conn(conn_index, remote_address, addr_type, timeout);
    if (result == -EINVAL) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (result < 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    if (result == 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_TIMEOUT);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_conn_param(int argc, const char **argv)
{
    int min_interval = 0;
    int max_interval = 0;
    int cur_interval = 0;
    int latency = 0;
    int timeout = 0;
    int i = 0;
    int connected_num = 0;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    
    for (i = 0; i < BLE_CONN_MAX_NUM; i++) {
        if (at_ble_is_connected(i) && at_ble_conn_get_param(i, &min_interval, &max_interval, &cur_interval, &latency, &timeout)) {
            at_report_string("+BLECONNPARAM:%d,%d,%d,%d,%d,%d\r\n",
                    i, min_interval, max_interval, cur_interval, latency, timeout);
            connected_num++;
        }
    }

    if (connected_num <= 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_conn_param(int argc, const char **argv)
{
    int conn_index = 0;
    int min_interval = 0;
    int max_interval = 0;
    int latency = 0;
    int timeout = 0;

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &min_interval);
    AT_CMD_PARSE_NUMBER(2, &max_interval);
    AT_CMD_PARSE_NUMBER(3, &latency);
    AT_CMD_PARSE_NUMBER(4, &timeout);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_conn_update_param(conn_index, min_interval, max_interval, latency, timeout);
        if (err != 0)
        {
            at_report_string("+BLECONNPARAM: %d,-1\r\n", conn_index);
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }

            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if (min_interval < 0x6 || min_interval > 0xC80)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (max_interval < 0x6 || max_interval > 0xC80)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (min_interval > max_interval)
       return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (latency < 0x0 || latency > 0x1F3)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (timeout < 0xA || timeout > 0xC80)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_ble_conn_update_param(conn_index, min_interval, max_interval, latency, timeout) != 0) {
        at_report_string("+BLECONNPARAM: %d,-1\r\n", conn_index);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_disconn(int argc, const char **argv)
{
    int conn_index = 0;

    AT_CMD_PARSE_NUMBER(0, &conn_index);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_disconn(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_datalen(int argc, const char **argv)
{
    int conn_index = 0;
    int tx_octets =  0;
    int tx_time = BLE_DATA_TX_TIME_1M_MAX_US;
    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &tx_octets);
    if (argc == 3) {
        AT_CMD_PARSE_NUMBER(2, &tx_time);
    }
    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_conn_update_datalen(conn_index, tx_octets,tx_time);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }

            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if (tx_octets < 0x1B || tx_octets > 0xFB)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (tx_time < 0x0 || tx_time > 17040)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_ble_conn_update_datalen(conn_index, tx_octets,tx_time)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_read_rssi(int argc, const char **argv)
{
    int conn_index;
    int8_t rssi;

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (!at_ble_is_valid_conn_idx(conn_index) || !at_ble_is_connected(conn_index)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_ble_conn_read_rssi(conn_index, &rssi) != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    at_report_string("+BLERDRSSI:%d\r\n", rssi);
    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_BT_WHITELIST)
static int at_setup_cmd_ble_whitelist(int argc, const char **argv)
{
    int operation;
    int address_type;
    char address[18];
    bt_addr_le_t peer;
    int err;

    AT_CMD_PARSE_NUMBER(0, &operation);
    if (operation < 0 || operation > 1 || argc == 2 || (operation == 1 && argc == 1)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }

    if (argc == 1) {
        err = bt_le_whitelist_clear();
    } else {
        AT_CMD_PARSE_NUMBER(1, &address_type);
        AT_CMD_PARSE_STRING(2, address, sizeof(address));
        if ((address_type != 0 && address_type != 1) ||
            bt_addr_le_from_str(address, address_type == 0 ? "public" : "random", &peer) != 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }

        err = operation == 1 ? bt_le_whitelist_add(&peer) : bt_le_whitelist_rem(&peer);
    }
    if (err != 0) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}
#endif

static int at_setup_cmd_ble_exchange_mtu(int argc, const char **argv)
{
    int conn_index = 0;

    AT_CMD_PARSE_NUMBER(0, &conn_index);

    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_conn_update_mtu(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_configure_mtu(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    for (int idx = 0; idx < BLE_CONN_MAX_NUM; idx++) {
        int mtu;
        if (at_ble_conn_get_mtu(idx, &mtu)) {
            at_report_string("+BLECFGMTU:%d,%d\r\n", idx, mtu);
        }
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_configure_mtu(int argc, const char **argv)
{
    int idx;
    int mtu;

    AT_CMD_PARSE_NUMBER(0, &idx);
    AT_CMD_PARSE_NUMBER(1, &mtu);
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (!at_ble_is_connected(idx) || mtu < 23 || mtu > 517) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (!at_ble_conn_configure_mtu(idx, mtu)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_gatts_service(int argc, const char **argv)
{
    int i;
    uint8_t uuid[16];
    uint8_t type;
    char uuid_string[33];
    uint8_t uuid_type;
    if (at_ble_gatts_default_report(false)) {
        return AT_RESULT_CODE_OK;
    }
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    for (i = 0; i < BLE_SRV_MAX_NUM; i++) {
        if (at_ble_gatts_service_get(i, uuid, &type,&uuid_type)) {
            if(uuid_type==0)
                hex_to_string(uuid, 2, uuid_string, sizeof(uuid_string));
            else
                hex_to_string(uuid, sizeof(uuid), uuid_string, sizeof(uuid_string));
            at_report_string("+BLEGATTSSRV:%d,\"%s\",%d,%d\r\n", i, uuid_string, type,uuid_type);
        }
    }

    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_ble_gatts_service_create(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    return at_ble_gatts_create_default() ? AT_RESULT_CODE_OK : AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

static int ble_gatts_service_set_started(int argc, const char **argv, bool started)
{
    int srv_idx = 0;
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (argc) {
        AT_CMD_PARSE_NUMBER(0, &srv_idx);
        if (srv_idx < 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    if (at_ble_gatts_default_set_started(srv_idx, started)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_cmd_ble_gatts_service_start(int argc, const char **argv)
{
    return ble_gatts_service_set_started(argc, argv, true);
}

static int at_cmd_ble_gatts_service_stop(int argc, const char **argv)
{
    return ble_gatts_service_set_started(argc, argv, false);
}

static int at_setup_cmd_ble_gatts_service_create(int argc, const char **argv)
{
    int srv_idx = 0;
    char srv_uuid_string[33]={0};
    int srv_type = 0;
    uint8_t srv_uuid[16]={0};
    int srv_uuid_len = 0;
    int uuid_type = 0;
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &srv_idx);
    AT_CMD_PARSE_STRING(1, srv_uuid_string, sizeof(srv_uuid_string));
    AT_CMD_PARSE_NUMBER(2, &srv_type);
    AT_CMD_PARSE_NUMBER(3, &uuid_type);

    if (srv_idx < 0 || srv_idx >= BLE_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(is_valid_uuid_string(srv_uuid_string))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    srv_uuid_len = utils_hex2bin(srv_uuid_string, strlen(srv_uuid_string), srv_uuid, sizeof(srv_uuid));
    if (srv_uuid_len != 16&&srv_uuid_len != 2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (srv_type != BLE_GATT_SRV_PRIMARY && srv_type != BLE_GATT_SRV_SECONDARY)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (uuid_type != 0 && uuid_type != 2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(srv_uuid_len==2&&uuid_type != 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(srv_uuid_len==16&&uuid_type!= 2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_gatts_service_set(srv_idx, srv_uuid, srv_type,uuid_type)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gatts_service_delete(int argc, const char **argv)
{
    int srv_idx = 0;

    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &srv_idx);

    if (srv_idx < 0 || srv_idx >= BLE_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (!at_ble_gatts_service_del(srv_idx)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gatts_service_register(int argc, const char **argv)
{
    int enable = 0;

    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &enable);
    if(enable!= 0 && enable!= 1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(at_ble_gatts_service_register(enable))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_gatts_char(int argc, const char **argv)
{
    int i, j;
    uint8_t uuid[16];
    uint32_t prop;
    uint32_t perm;
    uint8_t uuidtype;
    char uuid_string[33];
    if (at_ble_gatts_default_report(true)) {
        return AT_RESULT_CODE_OK;
    }

    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    for (i = 0; i < BLE_SRV_MAX_NUM; i++) {
        for (j = 0; j < BLE_CHAR_MAX_NUM; j++) {
            if (at_ble_gatts_service_char_get(i, j, uuid, &prop,&perm,&uuidtype)) {
                if(uuidtype==0)
                    hex_to_string(uuid, 2, uuid_string, sizeof(uuid_string));
                else
                    hex_to_string(uuid, sizeof(uuid), uuid_string, sizeof(uuid_string));
                at_report_string("+BLEGATTSCHAR:%d,%d,\"%s\",%d,%d,%d\r\n", i, j, uuid_string, prop,perm,uuidtype);
            }
        }
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gatts_char_create(int argc, const char **argv)
{
    int srv_idx = 0;
    int char_idx = 0;
    char char_uuid_string[33];
    int char_prop = 0;
    int char_perm = 0;
    int all_prop = BLE_GATT_CHAR_PROP_READ|BLE_GATT_CHAR_PROP_WRITE_WITHOUT_RESP|BLE_GATT_CHAR_PROP_NOTIFY|BLE_GATT_CHAR_PROP_WRITE|BLE_GATT_CHAR_PROP_INDICATE;
    int all_perm= BLE_GATT_PERM_READ|BLE_GATT_PERM_WRITE;
    uint8_t char_uuid[16];
    int char_uuid_len = 0;
    int uuid_type = 0;
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &srv_idx);
    AT_CMD_PARSE_NUMBER(1, &char_idx );
    AT_CMD_PARSE_STRING(2, char_uuid_string, sizeof(char_uuid_string));
    AT_CMD_PARSE_NUMBER(3, &char_prop);
    AT_CMD_PARSE_NUMBER(4, &char_perm);
    AT_CMD_PARSE_NUMBER(5, &uuid_type);
    if (srv_idx < 0 || srv_idx >= BLE_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_idx < 0 || char_idx >= BLE_CHAR_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(is_valid_uuid_string(char_uuid_string))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    char_uuid_len = utils_hex2bin(char_uuid_string, strlen(char_uuid_string), char_uuid, sizeof(char_uuid));
    if (char_uuid_len != 16&&char_uuid_len != 2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (uuid_type != 0 && uuid_type != 2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(char_uuid_len==2&&uuid_type != 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(char_uuid_len==16&&uuid_type!= 2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_prop & (~all_prop))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_perm&(~all_perm))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_gatts_service_char_set(srv_idx, char_idx, char_uuid, char_prop,char_perm,uuid_type)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int ble_gatts_receive_value(uint8_t *buffer, int length)
{
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    int received = 0;
    while (received < length) {
        int count = AT_CMD_DATA_RECV(buffer + received, length - received);
        if (count <= 0) {
            return -1;
        }
        received += count;
    }
    return 0;
}

static int at_setup_cmd_ble_gatts_set_attr(int argc, const char **argv)
{
    int srv_idx, char_idx, length;
    int desc_idx = 0;
    AT_CMD_PARSE_NUMBER(0, &srv_idx);
    AT_CMD_PARSE_NUMBER(1, &char_idx);
    if (argc == 4 && !at_arg_is_null(argv[2])) {
        AT_CMD_PARSE_NUMBER(2, &desc_idx);
        if (desc_idx < 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    AT_CMD_PARSE_NUMBER(argc - 1, &length);
    if (length <= 0 || length > BLE_GATT_ATTR_VALUE_MAX_LEN ||
        at_ble_gatts_default_value(srv_idx, char_idx, desc_idx, NULL, length)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    uint8_t buffer[BLE_GATT_ATTR_VALUE_MAX_LEN];
    if (ble_gatts_receive_value(buffer, length) ||
        at_ble_gatts_default_value(srv_idx, char_idx, desc_idx, buffer, length)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_service_changed(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER && at_ble_config->work_role != BLE_DUALMODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    int idx;
    AT_CMD_PARSE_NUMBER(0, &idx);
    if (at_ble_gatts_service_changed(idx)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int ble_gatts_send_default(int argc, const char **argv, bool indicate)
{
    if (argc != 4) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    int conn_idx, srv_idx, char_idx, length;
    AT_CMD_PARSE_NUMBER(0, &conn_idx);
    AT_CMD_PARSE_NUMBER(1, &srv_idx);
    AT_CMD_PARSE_NUMBER(2, &char_idx);
    AT_CMD_PARSE_NUMBER(3, &length);
    int mtu;
    if (!at_ble_conn_get_mtu(conn_idx, &mtu) || length < 1 || length > BLE_GATT_ATTR_VALUE_MAX_LEN ||
        length > mtu - 3 || at_ble_gatts_default_send(conn_idx, srv_idx, char_idx, NULL, length, indicate)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    uint8_t buffer[BLE_GATT_ATTR_VALUE_MAX_LEN];
    if (ble_gatts_receive_value(buffer, length) ||
        at_ble_gatts_default_send(conn_idx, srv_idx, char_idx, buffer, length, indicate)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gatts_notify(int argc, const char **argv)
{
    if (at_ble_gatts_default_active()) {
        return ble_gatts_send_default(argc, argv, false);
    }
    int conn_index = 0;
    int conn_index_valid __attribute__((unused)) = 0;
    int srv_idx = 0;
    int char_idx = 0;
    int length = 0;
    int recv_num = 0;
    int send_num = 0;

    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    
    
    AT_CMD_PARSE_NUMBER(0, &srv_idx);
    AT_CMD_PARSE_NUMBER(1, &char_idx );
    AT_CMD_PARSE_NUMBER(2, &length);
    AT_CMD_PARSE_OPT_NUMBER(3, &conn_index,conn_index_valid);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (srv_idx < 0 || srv_idx >= BLE_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_idx < 0 || char_idx >= BLE_CHAR_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (length <= 0 || length > 244) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    char *buffer = (char *)at_malloc(length);
    if (!buffer) {
        AT_BLE_CMD_PRINTF("malloc %d bytes failed\r\n", length);
        buffer = NULL;
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }
    at_response_result(AT_RESULT_CODE_OK);
    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while(recv_num < length) {
       recv_num += AT_CMD_DATA_RECV(buffer + recv_num, length - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);
    
    if (recv_num != length) {
        at_free(buffer);
        buffer = NULL;
        AT_BLE_CMD_PRINTF("Data reception incomplete: expected %d, got %d\r\n", length, recv_num);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    send_num = at_ble_gatts_service_notify(conn_index, srv_idx, char_idx, buffer, recv_num);
    at_free(buffer);
    buffer = NULL;


    if (send_num != recv_num) {
        return AT_RESULT_CODE_SEND_FAIL;
    }

    return AT_RESULT_CODE_SEND_OK;
}

static int at_setup_cmd_ble_gatts_indicate(int argc, const char **argv)
{
    if (at_ble_gatts_default_active()) {
        return ble_gatts_send_default(argc, argv, true);
    }
    int srv_idx = 0;
    int conn_index = 0;
    int conn_index_valid __attribute__((unused)) = 0;
    int char_idx = 0;
    int length = 0;
    int recv_num = 0;
    int send_num = 0;

    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    
    AT_CMD_PARSE_NUMBER(0, &srv_idx);
    AT_CMD_PARSE_NUMBER(1, &char_idx );
    AT_CMD_PARSE_NUMBER(2, &length);
    AT_CMD_PARSE_OPT_NUMBER(3, &conn_index,conn_index_valid);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (srv_idx < 0 || srv_idx >= BLE_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_idx < 0 || char_idx >= BLE_CHAR_MAX_NUM)
       return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (length <= 0 || length > 244) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    char *buffer = (char *)at_malloc(length);
    if (!buffer) {
        AT_BLE_CMD_PRINTF("malloc %d bytes failed\r\n", length);
        buffer = NULL;
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }

    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while(recv_num < length) {
       recv_num += AT_CMD_DATA_RECV(buffer + recv_num, length - recv_num);
    }
    at_report_string("Recv %d bytes\r\n", recv_num);
    if (recv_num != length) {
        at_free(buffer);
        buffer = NULL;
        AT_BLE_CMD_PRINTF("Data reception incomplete: expected %d, got %d\r\n", length, recv_num);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    send_num = at_ble_gatts_service_indicate(conn_index, srv_idx, char_idx, buffer, recv_num);
    at_free(buffer);
    buffer = NULL;

    if (send_num != recv_num) {
        return AT_RESULT_CODE_SEND_FAIL;
    }
    return AT_RESULT_CODE_SEND_OK;
}

static int at_setup_cmd_ble_gatts_read(int argc, const char **argv)
{
    int srv_idx = 0;
    int char_idx = 0;
    int length = 0;
    int recv_num = 0;
    int send_num = 0;
    
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &srv_idx);
    AT_CMD_PARSE_NUMBER(1, &char_idx );
    AT_CMD_PARSE_NUMBER(2, &length);

    if (srv_idx < 0 || srv_idx >= BLE_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_idx < 0 || char_idx >= BLE_CHAR_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (length < 0 || length > 244) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    if (length > 0) {
        char *buffer = (char *)at_malloc(length);
        if (!buffer) {
            AT_BLE_CMD_PRINTF("malloc %d bytes failed\r\n", length);
            buffer = NULL;
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
        }

        AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
        while(recv_num < length) {
            recv_num += AT_CMD_DATA_RECV(buffer + recv_num, length - recv_num);
        }
        at_report_string("Recv %d bytes\r\n", recv_num);
        if (recv_num != length) {
            at_free(buffer);
            buffer = NULL;
            AT_BLE_CMD_PRINTF("Data reception incomplete: expected %d, got %d\r\n", length, recv_num);
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
        send_num = at_ble_gatts_service_read(srv_idx, char_idx, buffer, recv_num);
        at_free(buffer);
        buffer = NULL;
    } else {
        send_num = at_ble_gatts_service_read(srv_idx, char_idx, NULL, 0);
    }

    if (send_num != recv_num) {
        return AT_RESULT_CODE_SEND_FAIL;
    }

    return AT_RESULT_CODE_SEND_OK;
}

static int ble_gattc_service_discover(int argc, const char **argv, bool esp_format)
{
    int conn_index = 0;

    AT_CMD_PARSE_NUMBER(0, &conn_index);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (at_ble_config->work_role != BLE_CLIENT && at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if (!at_ble_gattc_service_discover(conn_index, 5000, esp_format)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gattc_service_discover(int argc, const char **argv)
{
    return ble_gattc_service_discover(argc, argv, false);
}

static int at_setup_cmd_ble_gattc_primary_discover(int argc, const char **argv)
{
    return ble_gattc_service_discover(argc, argv, true);
}

static int ble_gattc_char_discover(int argc, const char **argv, bool esp_format)
{
    int conn_index = 0;
    int srv_idx = 0;

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &srv_idx);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (srv_idx < 1 || srv_idx > BLE_GATTC_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if (!at_ble_gattc_service_char_discover(conn_index, srv_idx, 5000, esp_format)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gattc_char_discover(int argc, const char **argv)
{
    return ble_gattc_char_discover(argc, argv, false);
}

static int at_setup_cmd_ble_gattc_esp_char_discover(int argc, const char **argv)
{
    return ble_gattc_char_discover(argc, argv, true);
}

static int at_setup_cmd_ble_gattc_included_discover(int argc, const char **argv)
{
    int idx;
    int srv_idx;

    AT_CMD_PARSE_NUMBER(0, &idx);
    AT_CMD_PARSE_NUMBER(1, &srv_idx);
    if (at_ble_config->work_role != BLE_CLIENT && at_ble_config->work_role != BLE_DUALMODE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (!at_ble_is_connected(idx) || srv_idx < 1 || srv_idx > BLE_GATTC_SRV_MAX_NUM) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    if (!at_ble_gattc_included_discover(idx, srv_idx, 5000)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gattc_write(int argc, const char **argv)
{
    int conn_index = 0;
    int srv_idx = 0;
    int char_idx = 0;
    int desc_idx = 0;
    int length = 0;
    int recv_num = 0;

    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &srv_idx);
    AT_CMD_PARSE_NUMBER(2, &char_idx );
    if (argc == 5 && !at_arg_is_null(argv[3])) {
        AT_CMD_PARSE_NUMBER(3, &desc_idx);
        if (desc_idx < 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    AT_CMD_PARSE_NUMBER(argc - 1, &length);

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (srv_idx < 1 || srv_idx > BLE_GATTC_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_idx < 1 || char_idx > BLE_GATTC_CHAR_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (length <= 0 || length > BLE_GATT_ATTR_VALUE_MAX_LEN ||
        !at_ble_gattc_is_writable(conn_index, srv_idx, char_idx, desc_idx)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    char *buffer = (char *)at_malloc(length);
    if (!buffer) {
        AT_BLE_CMD_PRINTF("malloc %d bytes failed\r\n", length);
        buffer = NULL;
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
    }

    AT_CMD_RESPONSE(AT_CMD_MSG_WAIT_DATA);
    while(recv_num < length) {
        int count = AT_CMD_DATA_RECV(buffer + recv_num, length - recv_num);
        if (count <= 0) {
            break;
        }
        recv_num += count;
    }

    if (recv_num != length) {
        at_free(buffer);
        buffer = NULL;
        AT_BLE_CMD_PRINTF("Data reception incomplete: expected %d, got %d\r\n", length, recv_num);
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    bool written = at_ble_gattc_service_write(conn_index, srv_idx, char_idx, desc_idx, buffer, recv_num);
    at_free(buffer);
    buffer = NULL;

    if (!written) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gattc_read(int argc, const char **argv)
{
    int conn_index = 0;
    int srv_idx = 0;
    int char_idx = 0;
    int desc_idx = 0;

    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &srv_idx);
    AT_CMD_PARSE_NUMBER(2, &char_idx );
    if (argc == 4 && !at_arg_is_null(argv[3])) {
        AT_CMD_PARSE_NUMBER(3, &desc_idx);
        if (desc_idx < 1) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (srv_idx < 1 || srv_idx > BLE_GATTC_SRV_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (char_idx < 1 || char_idx > BLE_GATTC_CHAR_MAX_NUM)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if (!at_ble_gattc_service_read(conn_index, srv_idx, char_idx, desc_idx, 5000)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }

    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_tx_power(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    at_report_string("+BLETXPWR:%d\r\n", at_ble_get_tx_power());
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_tx_power(int argc, const char **argv)
{
    int power = 0;

    AT_CMD_PARSE_NUMBER(0, &power);

    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_set_tx_power(power);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }

            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if(power<0||power>20)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (at_ble_set_tx_power(power) != 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_sec_param(int argc, const char **argv)
{
    struct at_ble_security params;

    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    at_ble_get_security(&params);
    at_report_string("+BLESECPARAM:%u,%u,%u,%u,%u,%u\r\n", params.auth, params.io, params.key_size, params.init_key,
                     params.rsp_key, params.strict);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_param(int argc, const char **argv)
{
    int auth, io, size, init, rsp, strict = 0;

    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (argc < 5) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_NUM_MISMATCH);
    }

    AT_CMD_PARSE_NUMBER(0, &auth);
    AT_CMD_PARSE_NUMBER(1, &io);
    AT_CMD_PARSE_NUMBER(2, &size);
    AT_CMD_PARSE_NUMBER(3, &init);
    AT_CMD_PARSE_NUMBER(4, &rsp);
    if (argc == 6) {
        AT_CMD_PARSE_NUMBER(5, &strict);
    }
    if (auth < 0 || auth > 13 || (auth & ~13) || auth == 5 || io < 0 || io > 4 || size < 7 || size > 16 || init < 0 ||
        init > 15 || rsp < 0 || rsp > 15 || strict < 0 || strict > 1) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    struct at_ble_security params = { auth, io, size, init, rsp, strict };
    return at_ble_set_security(&params) ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_cancel(int argc, const char **argv)
{
    int index = 0;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);;
    AT_CMD_PARSE_NUMBER(0, &index);
    if (!at_ble_is_valid_conn_idx(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_sec_auth_cancel(index);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }

            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if(at_ble_sec_auth_cancel(index)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_passkey_confirm(int argc, const char **argv)
{
    int index = 0;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    AT_CMD_PARSE_NUMBER(0, &index);
    if (!at_ble_is_valid_conn_idx(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_sec_auth_passkey_confirm(index);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if(at_ble_sec_auth_passkey_confirm(index)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_pairing_confirm(int argc, const char **argv)
{
    int index = 0;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    AT_CMD_PARSE_NUMBER(0, &index);
    if (!at_ble_is_valid_conn_idx(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_sec_auth_pairing_confirm(index);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if(at_ble_sec_auth_pairing_confirm(index)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_passkey(int argc, const char **argv)
{
    int index = 0;
    int key   = 0;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_NUMBER(1, &key);
    if (!at_ble_is_valid_conn_idx(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_sec_auth_passkey(index,key);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if (key > 999999|| key < 0) 
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(at_ble_sec_auth_passkey(index,key)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

static int at_query_cmd_ble_ltk_list(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    at_ble_get_ltk_list();
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_unpair(int argc, const char **argv)
{
    char addr_string[18];
    uint8_t remote_address[6];
    int addrtype = 0;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    AT_CMD_PARSE_STRING(0, addr_string, sizeof(addr_string));
    AT_CMD_PARSE_NUMBER(1, &addrtype);
    if (get_mac_from_string(addr_string, remote_address) != 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (addrtype != 0 && addrtype != 1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(at_ble_get_unpair((char *)remote_address,addrtype))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_sec_start(int argc, const char **argv)
{
    int index = 0;
    int lvl   = 0;
    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_NUMBER(1, &lvl);
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if (!at_ble_is_valid_conn_idx(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_sec_start_security(index,lvl);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if(lvl<0||lvl>4)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(at_ble_sec_start_security(index,lvl)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_BT_SMP)
static int at_setup_cmd_ble_encrypt(int argc, const char **argv)
{
    int idx, action;
    AT_CMD_PARSE_NUMBER(0, &idx);
    AT_CMD_PARSE_NUMBER(1, &action);
    if (action < 0 || action > 3 || !at_ble_is_connected(idx)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    return at_ble_sec_encrypt(idx, action) ? AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL) : AT_RESULT_CODE_OK;
}

static int ble_reply_to_security_request(int argc, const char **argv, bool passkey_confirmation)
{
    int idx, accept;
    AT_CMD_PARSE_NUMBER(0, &idx);
    AT_CMD_PARSE_NUMBER(1, &accept);
    if ((accept != 0 && accept != 1) || !at_ble_is_connected(idx)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    int err;
    if (!accept) {
        err = at_ble_sec_auth_cancel(idx);
    } else if (passkey_confirmation) {
        err = at_ble_sec_auth_passkey_confirm(idx);
    } else {
        err = at_ble_sec_auth_pairing_confirm(idx);
    }
    return err ? AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL) : AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_encrypt_reply(int argc, const char **argv)
{
    return ble_reply_to_security_request(argc, argv, false);
}

static int at_setup_cmd_ble_confirm_reply(int argc, const char **argv)
{
    return ble_reply_to_security_request(argc, argv, true);
}

static int at_query_cmd_ble_bonded_devices(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    at_ble_sec_report_bonds();
    return AT_RESULT_CODE_OK;
}

static int at_cmd_ble_clear_bonds(int argc, const char **argv)
{
    int idx = -1;
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    if (argc) {
        AT_CMD_PARSE_NUMBER(0, &idx);
        if (idx < 0) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
    }
    return at_ble_sec_clear_bonds(idx) ? AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL) : AT_RESULT_CODE_OK;
}

#if defined(CONFIG_BT_FIXED_PASSKEY)
static int at_query_cmd_ble_static_key(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    at_report_string("+BLESETKEY:%d\r\n", at_ble_sec_get_static_key());
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_static_key(int argc, const char **argv)
{
    int key;
    if (at_ble_config->work_role == BLE_DISABLE) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    }
    AT_CMD_PARSE_NUMBER(0, &key);
    if (key < 0 || key > 999999) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    return at_ble_sec_set_static_key(key) ? AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL) : AT_RESULT_CODE_OK;
}
#endif
#endif

static int at_setup_cmd_ble_gattc_subscribe(int argc, const char **argv)
{
    int index = 0;
    int c_handle = 0;
    int v_handle = 0;
    int val = 0;
    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &index);
    AT_CMD_PARSE_NUMBER(1, &c_handle);
    AT_CMD_PARSE_NUMBER(2, &v_handle);
    AT_CMD_PARSE_NUMBER(3, &val);
    if (!at_ble_is_valid_conn_idx(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(val!=1&&val!=2)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_subscribe(index,c_handle,v_handle,val);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if (at_ble_subscribe(index,c_handle,v_handle,val)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif

    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_gattc_unsubscribe(int argc, const char **argv)
{
    int conn_index = 0;
    int value_handle = 0;
    if (at_ble_config->work_role != BLE_CLIENT&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &value_handle );

    if (!at_ble_is_valid_conn_idx(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (!at_ble_is_connected(conn_index))
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_unsubscribe(conn_index,value_handle);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if (at_ble_unsubscribe(conn_index,value_handle)!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif

    return AT_RESULT_CODE_OK;
}

#if defined(CONFIG_BT_BAS_SERVER)
static int at_exe_cmd_ble_bas_register(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_bas_init!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    if(at_ble_register_bas()==0)
    {
        at_ble_config->ble_bas_init = 1;
        return AT_RESULT_CODE_OK;
    }
        
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

static int at_exe_cmd_ble_bas_unregister(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_bas_init!=1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);

    if(at_ble_unregister_bas()==0)
    {
        at_ble_config->ble_bas_init = 0;
        return AT_RESULT_CODE_OK;
    }
        
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

static int at_query_cmd_ble_bas_getlevel(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_bas_init==0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_get_battery_level()!=-1)
    {
        at_report_string("+BLEBASLEVEL:%d\r\n",at_ble_get_battery_level());
        return AT_RESULT_CODE_OK;
    }
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

static int at_setup_cmd_ble_bas_setlevel(int argc, const char **argv)
{
    
    int conn_index = 0;
    int value_handle = 0;
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_bas_init==0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    AT_CMD_PARSE_NUMBER(0, &conn_index);
    AT_CMD_PARSE_NUMBER(1, &value_handle );
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_set_battery_level(conn_index, value_handle);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if(value_handle<0||value_handle>100)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(at_ble_set_battery_level(conn_index, value_handle)!=0)
         return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
}

#endif

static int at_exe_cmd_ble_ias_register(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_ias_init!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    if(at_ble_register_ias()==0)
    {
        at_ble_config->ble_ias_init = 1;
        return AT_RESULT_CODE_OK;
    }
        
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

static int at_exe_cmd_ble_ias_unregister(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_ias_init!=1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_unregister_ias()==0)
    {
        at_ble_config->ble_ias_init = 0;
        return AT_RESULT_CODE_OK;
    }
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

#if defined (CONFIG_BT_DIS_SERVER)
static int at_setup_cmd_ble_dis_register(int argc, const char **argv)
{
    int vid_src;
    int vid;
    int pid;
    int pnp_ver;
    AT_CMD_PARSE_NUMBER(0, &vid_src);
    AT_CMD_PARSE_NUMBER(1, &vid);
    AT_CMD_PARSE_NUMBER(2, &pid);
    AT_CMD_PARSE_NUMBER(3, &pnp_ver);
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_dis_init!=0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    if (vid_src < 0 || vid_src > 255)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (vid < 0 || vid > 65535)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (pid < 0 || pid > 65535)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (pnp_ver < 0 || pnp_ver > 65535)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);

    if(at_ble_register_dis(vid_src, vid, pid, pnp_ver)==0)
    {
        at_ble_config->ble_dis_init = 1;
        return AT_RESULT_CODE_OK;
    }

    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);

}

static int at_exe_cmd_ble_dis_unregister(int argc, const char **argv)
{
    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_dis_init!=1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_unregister_dis()==0)
    {
        at_ble_config->ble_dis_init = 0;
        return AT_RESULT_CODE_OK;
    }
    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

#if defined(CONFIG_BT_SETTINGS) && defined(CONFIG_BT_GATT_DIS_SETTINGS)
static int at_setup_cmd_ble_dis_set(int argc, const char **argv)
{
    char disname_string[21+1] = {0};
    char disname_value[21+1]  = {0};
    int  disname_value_len  =  0 ;
    AT_CMD_PARSE_STRING(0, disname_string, sizeof(disname_string));
    AT_CMD_PARSE_STRING(1, disname_value, sizeof(disname_value));
    AT_CMD_PARSE_NUMBER(2, &disname_value_len);

    if (at_ble_config->work_role != BLE_SERVER&&at_ble_config->work_role != BLE_DUALMODE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(at_ble_config->ble_dis_init!=1)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    #if defined(CONFIG_BLE_HOST_CHECK)
    {
        int err = 0;
        err = at_ble_dis_set(disname_string,disname_value,disname_value_len);
        if (err != 0)
        {
            if (err == -EINVAL)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
            }
            if (err == -EACCES)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
            }
            if (err == -ENOBUFS)
            {
                return AT_RESULT_WITH_SUB_CODE(AT_SUB_NO_MEMORY);
            }
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
        }
    }
    #else
    {
    if (strlen(disname_string) <= 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if (strlen(disname_value) <= 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(disname_value_len<=0 || disname_value_len >21)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(strlen(disname_value)!=disname_value_len)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    if(at_ble_dis_set(disname_string,disname_value,disname_value_len)!= 0)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
    }
    #endif
    return AT_RESULT_CODE_OK;
    
}
#endif
#endif

int at_setup_cmd_ble_gap_appearance(int argc, const char **argv)
{
    int  device_appearance  =  0 ;
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    AT_CMD_PARSE_NUMBER(0,&device_appearance);
    if(device_appearance < 0||device_appearance>0xFFFF)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID); 
    bt_gap_set_local_device_appearance(device_appearance);
    return AT_RESULT_CODE_OK;

}

static int at_exe_cmd_ble_generate_aes_iv(int argc, const char **argv)
{
    if (at_ble_config->work_role == BLE_DISABLE)
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_INIT);
    if(!at_ble_generate_aes_iv())
        return AT_RESULT_CODE_OK;

    return AT_RESULT_WITH_SUB_CODE(AT_SUB_CMD_EXEC_FAIL);
}

static int at_query_cmd_ble_spp_config(int argc, const char **argv)
{
    const struct at_ble_spp_config *cfg = &at_ble_spp_config;
    at_report_string("+BLESPPCFG:%u,%u,%u,%u,%u\r\n", cfg->tx_service, cfg->tx_characteristic, cfg->rx_service,
                     cfg->rx_characteristic, cfg->reconnect);
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_spp_config(int argc, const char **argv)
{
    int enabled, tx_service, tx_char, rx_service, rx_char, reconnect = 1;
    AT_CMD_PARSE_NUMBER(0, &enabled);
    if (!enabled && argc == 1) {
        at_ble_spp_config = (struct at_ble_spp_config){ .reconnect = 1 };
        return AT_RESULT_CODE_OK;
    }
    if (enabled != 1 || argc < 5) {
        return AT_RESULT_CODE_ERROR;
    }
    AT_CMD_PARSE_NUMBER(1, &tx_service);
    AT_CMD_PARSE_NUMBER(2, &tx_char);
    AT_CMD_PARSE_NUMBER(3, &rx_service);
    AT_CMD_PARSE_NUMBER(4, &rx_char);
    if (argc == 6) {
        AT_CMD_PARSE_NUMBER(5, &reconnect);
    }
    if (tx_service < 1 || tx_service > UINT8_MAX || tx_char < 1 || tx_char > UINT8_MAX || rx_service < 1 ||
        rx_service > UINT8_MAX || rx_char < 1 || rx_char > UINT8_MAX || (reconnect != 0 && reconnect != 1)) {
        return AT_RESULT_CODE_ERROR;
    }
    at_ble_spp_config = (struct at_ble_spp_config){ tx_service, tx_char, rx_service, rx_char, reconnect };
    return AT_RESULT_CODE_OK;
}

static int at_exe_cmd_ble_spp(int argc, const char **argv)
{
    return at_ble_spp_start() ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_ble_cmd[] = {
    { "+BLESPPCFG", at_query_cmd_ble_spp_config, at_setup_cmd_ble_spp_config, NULL, 1, 6 },
    { "+BLESPP", NULL, NULL, at_exe_cmd_ble_spp, 0, 0 },
    { "+BLEINIT", at_query_cmd_ble_init, at_setup_cmd_ble_init, NULL, 1, 1 },
    { "+BLEADDR", at_query_cmd_ble_addr, at_setup_cmd_ble_addr, NULL, 1, 2 },
    { "+BLESTATICADDR", at_query_cmd_ble_static_addr, at_setup_cmd_ble_static_addr, NULL, 1, 1 },
    { "+BLENAME", at_query_cmd_ble_name, at_setup_cmd_ble_name, NULL, 1, 1 },
#if defined(CONFIG_ATMODULE_BLE_OTA)
    { "+BLEOTA", at_query_cmd_ble_ota, at_setup_cmd_ble_ota, NULL, 1, 1 },
    { "+BLEOTANAME", at_query_cmd_ble_ota_name, at_setup_cmd_ble_ota_name, NULL, 1, 1 },
#endif
#if defined(CONFIG_ATMODULE_BLUFI)
    { "+BLUFI", at_query_cmd_blufi, at_setup_cmd_blufi, NULL, 1, 2 },
    { "+BLUFINAME", at_query_cmd_blufi_name, at_setup_cmd_blufi_name, NULL, 1, 1 },
/* TODO: AT+BLUFISEND. */
#endif
    { "+BLESCANPARAM", at_query_cmd_ble_scan_param, at_setup_cmd_ble_scan_param, NULL, 5, 5 },
    { "+BLESCAN", NULL, at_setup_cmd_ble_scan, NULL, 1, 5 },
    { "+BLESCANRSPDATA", NULL, at_setup_cmd_ble_scan_rsp_data, NULL, 1, 1 },
    { "+BLEADVPARAM", at_query_cmd_ble_adv_param, at_setup_cmd_ble_adv_param, NULL, 4, 8 },
    { "+BLEADVDATA", NULL, at_setup_cmd_ble_adv_data, NULL, 1, 1 },
    { "+BLEADVDATAEX", at_query_cmd_ble_adv_data_ex, at_setup_cmd_ble_adv_data_ex, NULL, 4, 4 },
    { "+BLEADVSTART", NULL, NULL, at_exe_cmd_ble_adv_start, 0, 0 },
    { "+BLEADVSTOP", NULL, NULL, at_exe_cmd_ble_adv_stop, 0, 0 },
    { "+BLECONN", at_query_cmd_ble_conn, at_setup_cmd_ble_conn, NULL, 2, 4 },
    { "+BLECONNPARAM", at_query_cmd_ble_conn_param, at_setup_cmd_ble_conn_param, NULL, 5, 5 },
    { "+BLEDISCONN", NULL, at_setup_cmd_ble_disconn, NULL, 1, 1 },
    { "+BLEDATALEN", NULL, at_setup_cmd_ble_datalen, NULL, 2, 3 },
    { "+BLERDRSSI", NULL, at_setup_cmd_ble_read_rssi, NULL, 1, 1 },
#if defined(CONFIG_BT_WHITELIST)
    { "+BLEWL", NULL, at_setup_cmd_ble_whitelist, NULL, 1, 3 },
#endif
    { "+BLEEXCHANGEMTU", NULL, at_setup_cmd_ble_exchange_mtu, NULL, 1, 1 },
    { "+BLECFGMTU", at_query_cmd_ble_configure_mtu, at_setup_cmd_ble_configure_mtu, NULL, 2, 2 },
    { "+BLEGATTSSRV", at_query_cmd_ble_gatts_service, NULL, NULL, 0, 0 },
    { "+BLEGATTSSRVCRE", NULL, at_setup_cmd_ble_gatts_service_create, at_exe_cmd_ble_gatts_service_create, 4, 4 },
    { "+BLEGATTSSRVSTART", NULL, at_cmd_ble_gatts_service_start, at_cmd_ble_gatts_service_start, 1, 1 },
    { "+BLEGATTSSRVSTOP", NULL, at_cmd_ble_gatts_service_stop, at_cmd_ble_gatts_service_stop, 1, 1 },
    { "+BLEGATTSSRVDEL", NULL, at_setup_cmd_ble_gatts_service_delete, NULL, 1, 1 },
    { "+BLEGATTSREGISTER", NULL, at_setup_cmd_ble_gatts_service_register, NULL, 1, 1 },
    { "+BLEGATTSCHAR", at_query_cmd_ble_gatts_char, NULL, NULL, 0, 0 },
    { "+BLEGATTSCHARCRE", NULL, at_setup_cmd_ble_gatts_char_create, NULL, 6, 6 },
    { "+BLEGATTSSETATTR", NULL, at_setup_cmd_ble_gatts_set_attr, NULL, 3, 4 },
    { "+BLEGATTSNTFY", NULL, at_setup_cmd_ble_gatts_notify, NULL, 3, 4 },
    { "+BLESRVCHG", NULL, at_setup_cmd_ble_service_changed, NULL, 1, 1 },
    { "+BLEGATTSIND", NULL, at_setup_cmd_ble_gatts_indicate, NULL, 3, 4 },
    { "+BLEGATTSRD", NULL, at_setup_cmd_ble_gatts_read, NULL, 3, 3 },
    { "+BLEGATTCSRVDIS", NULL, at_setup_cmd_ble_gattc_service_discover, NULL, 1, 1 },
    { "+BLEGATTCPRIMSRV", NULL, at_setup_cmd_ble_gattc_primary_discover, NULL, 1, 1 },
    { "+BLEGATTCINCLSRV", NULL, at_setup_cmd_ble_gattc_included_discover, NULL, 2, 2 },
    { "+BLEGATTCCHARDIS", NULL, at_setup_cmd_ble_gattc_char_discover, NULL, 2, 2 },
    { "+BLEGATTCCHAR", NULL, at_setup_cmd_ble_gattc_esp_char_discover, NULL, 2, 2 },
    { "+BLEGATTCWR", NULL, at_setup_cmd_ble_gattc_write, NULL, 4, 5 },
    { "+BLEGATTCRD", NULL, at_setup_cmd_ble_gattc_read, NULL, 3, 4 },
    { "+BLEGATTCSUBSCRIBE", NULL, at_setup_cmd_ble_gattc_subscribe, NULL, 4, 4 },
    { "+BLEGATTCUNSUBSCRIBE", NULL, at_setup_cmd_ble_gattc_unsubscribe, NULL, 2, 2 },
    { "+BLETXPWR", at_query_cmd_ble_tx_power, at_setup_cmd_ble_tx_power, NULL, 1, 1 },
#if defined(CONFIG_BT_SMP)
    { "+BLEENC", NULL, at_setup_cmd_ble_encrypt, NULL, 2, 2 },
    { "+BLEENCRSP", NULL, at_setup_cmd_ble_encrypt_reply, NULL, 2, 2 },
    { "+BLEKEYREPLY", NULL, at_setup_cmd_ble_sec_passkey, NULL, 2, 2 },
    { "+BLECONFREPLY", NULL, at_setup_cmd_ble_confirm_reply, NULL, 2, 2 },
    { "+BLEENCDEV", at_query_cmd_ble_bonded_devices, NULL, NULL, 0, 0 },
    { "+BLEENCCLEAR", NULL, at_cmd_ble_clear_bonds, at_cmd_ble_clear_bonds, 1, 1 },
#if defined(CONFIG_BT_FIXED_PASSKEY)
    { "+BLESETKEY", at_query_cmd_ble_static_key, at_setup_cmd_ble_static_key, NULL, 1, 1 },
#endif
#endif
    { "+BLESECPARAM", at_query_cmd_ble_sec_param, at_setup_cmd_ble_sec_param, NULL, 5, 6 },
    { "+BLESECCANNEL", NULL, at_setup_cmd_ble_sec_cancel, NULL, 1, 1 },
    { "+BLESECPASSKEYCONFIRM", NULL, at_setup_cmd_ble_sec_passkey_confirm, NULL, 1, 1 },
    { "+BLESECPAIRINGCONFIRM", NULL, at_setup_cmd_ble_sec_pairing_confirm, NULL, 1, 1 },
    { "+BLESECPASSKEY", NULL, at_setup_cmd_ble_sec_passkey, NULL, 2, 2 },
    { "+BLESECGETLTKLIST", at_query_cmd_ble_ltk_list, NULL, NULL, 0, 0 },
    { "+BLESECUNPAIR", NULL, at_setup_cmd_ble_sec_unpair, NULL, 2, 2 },
    { "+BLESECSTART", NULL, at_setup_cmd_ble_sec_start, NULL, 2, 2 },
#if defined(CONFIG_BT_BAS_SERVER)
    {"+BLEBASINIT", NULL, NULL, at_exe_cmd_ble_bas_register, 0, 0},
    {"+BLEBASDEINIT", NULL, NULL, at_exe_cmd_ble_bas_unregister, 0, 0},
    {"+BLEBASLVLGET", at_query_cmd_ble_bas_getlevel, NULL,NULL, 0, 0},
    {"+BLEBASLVLSET", NULL, at_setup_cmd_ble_bas_setlevel, NULL, 2, 2},
#endif
#if defined (CONFIG_BT_IAS_SERVER)
    {"+BLEIASINIT", NULL, NULL, at_exe_cmd_ble_ias_register, 0, 0},
    {"+BLEIASDEINIT", NULL, NULL, at_exe_cmd_ble_ias_unregister, 0, 0},
#endif
#if defined (CONFIG_BT_DIS_SERVER)
    {"+BLEDISINIT", NULL, at_setup_cmd_ble_dis_register, NULL, 4, 4},
    {"+BLEDISDEINIT", NULL, NULL, at_exe_cmd_ble_dis_unregister, 0, 0},
#if defined(CONFIG_BT_SETTINGS) && defined(CONFIG_BT_GATT_DIS_SETTINGS)
    {"+BLEDISSET", NULL, at_setup_cmd_ble_dis_set,NULL, 3, 3},
#endif
#endif
    {"+BLESETGAPAPPEARANCE", NULL, at_setup_cmd_ble_gap_appearance, NULL, 1, 1},
    {"+BLEAESIV", NULL, NULL, at_exe_cmd_ble_generate_aes_iv, 0, 0},
    {NULL, NULL, NULL, NULL, 0, 0},
};

#if defined(CONFIG_ATMODULE_NETWORK) || defined(CONFIG_ATMODULE_BLE_HID)
static int at_ble_cmd_guard(void)
{
#ifdef CONFIG_ATMODULE_NETWORK
    if (at_net_config && at_net_config->cip_mode == NET_MODE_TRANS) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
#endif
    return AT_RESULT_CODE_OK;
}
#endif

#if defined(CONFIG_ATMODULE_BLE_HID)
static int at_ble_regular_cmd_guard(void)
{
    if (at_ble_hid_active()) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_NOT_ALLOWED);
    }
    return at_ble_cmd_guard();
}

static bool at_ble_hid_parse_arg(const char *arg, int min, int max, int *value)
{
    if (!arg || (!(arg[0] >= '0' && arg[0] <= '9') && arg[0] != '-')) {
        return false;
    }

    char *end;
    long number = strtol(arg, &end, 10);
    if (end == arg || *end || number < min || number > max) {
        return false;
    }
    *value = number;
    return true;
}

static int at_query_cmd_ble_hid_init(int argc, const char **argv)
{
    at_report_string("+BLEHIDINIT:%d\r\n", at_ble_hid_active());
    return AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_hid_init(int argc, const char **argv)
{
    int enable;
    if (!at_ble_hid_parse_arg(argv[0], 0, 1, &enable)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    int err = enable ? at_ble_hid_start() : at_ble_hid_stop();
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_hid_keyboard(int argc, const char **argv)
{
    int modifiers;
    int hold = 0;
    uint8_t keys[HOGP_KEY_COUNT];

    if (!at_ble_hid_parse_arg(argv[0], 0, UINT8_MAX, &modifiers)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }
    for (size_t i = 0; i < HOGP_KEY_COUNT; i++) {
        int key;
        if (!at_ble_hid_parse_arg(argv[i + 1], 0, UINT8_MAX, &key)) {
            return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
        }
        keys[i] = key;
    }
    if (argc == HOGP_KEY_COUNT + 2 && !at_ble_hid_parse_arg(argv[argc - 1], 0, 1, &hold)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    struct bt_conn *peer = at_ble_hid_peer_get();
    if (!peer) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = hogp_send_keyboard(peer, modifiers, keys);
    if (!err && !hold) {
        const uint8_t released[HOGP_KEY_COUNT] = { 0 };
        err = hogp_send_keyboard(peer, modifiers, released);
    }
    bt_conn_unref(peer);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_hid_mouse(int argc, const char **argv)
{
    int buttons, x, y, wheel;

    if (!at_ble_hid_parse_arg(argv[0], 0, HOGP_MOUSE_BUTTON_MASK, &buttons) ||
        !at_ble_hid_parse_arg(argv[1], -INT8_MAX, INT8_MAX, &x) ||
        !at_ble_hid_parse_arg(argv[2], -INT8_MAX, INT8_MAX, &y) ||
        !at_ble_hid_parse_arg(argv[3], -INT8_MAX, INT8_MAX, &wheel)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    struct bt_conn *peer = at_ble_hid_peer_get();
    if (!peer) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = hogp_send_mouse(peer, buttons, x, y, wheel);
    bt_conn_unref(peer);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static int at_setup_cmd_ble_hid_consumer(int argc, const char **argv)
{
    int usage;
    if (!at_ble_hid_parse_arg(argv[0], 0, HOGP_CONSUMER_USAGE_MAX, &usage)) {
        return AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID);
    }

    struct bt_conn *peer = at_ble_hid_peer_get();
    if (!peer) {
        return AT_RESULT_CODE_ERROR;
    }
    int err = hogp_send_consumer(peer, usage);
    if (!err && usage) {
        err = hogp_send_consumer(peer, 0);
    }
    bt_conn_unref(peer);
    return err ? AT_RESULT_CODE_ERROR : AT_RESULT_CODE_OK;
}

static const at_cmd_struct at_ble_hid_cmd[] = {
    { "+BLEHIDINIT", at_query_cmd_ble_hid_init, at_setup_cmd_ble_hid_init, NULL, 1, 1 },
    { "+BLEHIDKB", NULL, at_setup_cmd_ble_hid_keyboard, NULL, HOGP_KEY_COUNT + 1, HOGP_KEY_COUNT + 2 },
    { "+BLEHIDMUS", NULL, at_setup_cmd_ble_hid_mouse, NULL, 4, 4 },
    { "+BLEHIDCONSUMER", NULL, at_setup_cmd_ble_hid_consumer, NULL, 1, 1 },
    { NULL, NULL, NULL, NULL, 0, 0 },
};
#endif

bool at_ble_cmd_regist(void)
{
    at_ble_config_init();

    at_register_function(at_ble_config_default, at_ble_stop);
    
    at_func guard = NULL;
#if defined(CONFIG_ATMODULE_BLE_HID)
    guard = at_ble_regular_cmd_guard;
#elif defined(CONFIG_ATMODULE_NETWORK)
    guard = at_ble_cmd_guard;
#endif
    if (at_cmd_register_guarded(at_ble_cmd, sizeof(at_ble_cmd) / sizeof(at_ble_cmd[0]), guard) != 0) {
        return false;
    }
#if defined(CONFIG_ATMODULE_BLE_HID)
    if (at_cmd_register_guarded(at_ble_hid_cmd, sizeof(at_ble_hid_cmd) / sizeof(at_ble_hid_cmd[0]), at_ble_cmd_guard) != 0) {
        at_cmd_unregister(at_ble_cmd, sizeof(at_ble_cmd) / sizeof(at_ble_cmd[0]));
        return false;
    }
#endif
    return at_ble_start() == 0;
}

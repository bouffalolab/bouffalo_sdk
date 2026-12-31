#include "rfparam_adapter.h"
#include "wl_api.h"
#include "sysinit.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(BL616)
#include "bl616_aon.h"
#include "bl616_mfg_media.h"
#include "bl616_hbn.h"
#endif

#if defined(BL618DG)
#include "bl618dg_aon.h"
#include "bl618dg_hbn.h"
#include "bl618dg_mfg_media.h"
#include "rfparam_bl618dg_flash_otp.h"
#endif

#if defined(BL616CL)
#include "bl616cl_aon.h"
#include "bl616cl_hbn.h"
#include "bl616cl_mfg_media.h"
#include "rfparam_bl616cl_flash_otp.h"

#define RFPARAM_MEDIA_EFUSE RFPARAM_BL616CL_MEDIA_EFUSE
#define RFPARAM_MEDIA_FLASH_OTP RFPARAM_BL616CL_MEDIA_FLASH_OTP
#define rfparam_chip_flash_otp_read_bz_poweroffset rfparam_bl616cl_flash_otp_read_bz_poweroffset
#define rfparam_chip_flash_otp_read_capcode rfparam_bl616cl_flash_otp_read_capcode
#define rfparam_chip_flash_otp_read_hp_poweroffset rfparam_bl616cl_flash_otp_read_hp_poweroffset
#define rfparam_chip_flash_otp_read_lp_poweroffset rfparam_bl616cl_flash_otp_read_lp_poweroffset
#define rfparam_chip_flash_otp_read_temperature_mp rfparam_bl616cl_flash_otp_read_temperature_mp
#define rfparam_chip_get_rf_param_media rfparam_bl616cl_get_rf_param_media
#elif defined(BL602P)
#include "bl602p_aon.h"
#include "bl602p_hbn.h"
#include "bl602p_mfg_media.h"
#include "rfparam_bl602p_flash_otp.h"

#define RFPARAM_MEDIA_EFUSE RFPARAM_BL602P_MEDIA_EFUSE
#define RFPARAM_MEDIA_FLASH_OTP RFPARAM_BL602P_MEDIA_FLASH_OTP
#define rfparam_chip_flash_otp_read_bz_poweroffset rfparam_bl602p_flash_otp_read_bz_poweroffset
#define rfparam_chip_flash_otp_read_capcode rfparam_bl602p_flash_otp_read_capcode
#define rfparam_chip_flash_otp_read_hp_poweroffset rfparam_bl602p_flash_otp_read_hp_poweroffset
#define rfparam_chip_flash_otp_read_lp_poweroffset rfparam_bl602p_flash_otp_read_lp_poweroffset
#define rfparam_chip_flash_otp_read_temperature_mp rfparam_bl602p_flash_otp_read_temperature_mp
#define rfparam_chip_get_rf_param_media rfparam_bl602p_get_rf_param_media
#endif

#define DBG_TAG "rfparam"
#include "log.h"

BFLB_LOG_DEFINE_TAG(RFPARAM, DBG_TAG, true);

#undef BFLB_LOG_TAG
#define BFLB_LOG_TAG        BFLB_LOG_GET_TAG(RFPARAM)

#define rfparam_printf(...) LOG_I(__VA_ARGS__)

// static uint8_t g_rfparam_buf[RFPARAM_WL_API_MEM_SIZE] = {0};
static struct wl_cfg_t *g_rfparam_cfg = NULL;
static uint8_t g_rfparam_init_mode = WL_API_MODE_ALL;
static bool g_rfparam_initialized;
static uint32_t g_tlv_base_addr;

#if defined(BL616CL) || defined(BL602P)
static int rfparam_read_hp_poweroffset(int8_t value[14], uint8_t reload, const char **source)
{
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_FLASH_OTP) {
        *source = "flash otp";
        return rfparam_chip_flash_otp_read_hp_poweroffset(value, reload);
    }
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_EFUSE) {
        *source = "efuse";
        return mfg_media_read_hp_poweroffset_with_lock(value, reload);
    }
    return -1;
}

static int rfparam_read_lp_poweroffset(int8_t value[14], uint8_t reload, const char **source)
{
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_FLASH_OTP) {
        *source = "flash otp";
        return rfparam_chip_flash_otp_read_lp_poweroffset(value, reload);
    }
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_EFUSE) {
        *source = "efuse";
        return mfg_media_read_lp_poweroffset_with_lock(value, reload);
    }
    return -1;
}

static int rfparam_read_bz_poweroffset(int8_t value[5], uint8_t reload, const char **source)
{
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_FLASH_OTP) {
        *source = "flash otp";
        return rfparam_chip_flash_otp_read_bz_poweroffset(value, reload);
    }
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_EFUSE) {
        *source = "efuse";
        return mfg_media_read_bz_poweroffset_with_lock(value, reload);
    }
    return -1;
}

static int rfparam_read_capcode(uint8_t *value, uint8_t reload, const char **source)
{
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_FLASH_OTP) {
        *source = "flash otp";
        return rfparam_chip_flash_otp_read_capcode(value, reload);
    }
    if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_EFUSE) {
        *source = "efuse";
        return mfg_media_read_xtal_capcode_with_lock(value, reload);
    }
    return -1;
}
#endif

void rfparam_array_printf(char *str, void *buf, uint32_t buf_len, int type)
{
    uint32_t i;
    uint8_t *a = NULL;
    int8_t *b = NULL;
    uint16_t *c = NULL;
    int16_t *d = NULL;

    rfparam_printf("%s[%d]: ", str, buf_len);

    switch (type) {
        case TYPE_UINT8:
            a = (uint8_t *)buf;
            for (i = 0; i < buf_len; i++) {
                printf("%d,", (int)a[i]);
            }
            break;
        case TYPE_INT8:
            b = (int8_t *)buf;
            for (i = 0; i < buf_len; i++) {
                printf("%d,", (int)b[i]);
            }
            break;
        case TYPE_UINT16:
            c = (uint16_t *)buf;
            for (i = 0; i < buf_len; i++) {
                printf("%d,", (int)c[i]);
            }
            break;
        case TYPE_INT16:
            d = (int16_t *)buf;
            for (i = 0; i < buf_len; i++) {
                printf("%d,", (int)d[i]);
            }
            break;
        default:
            break;
    }
    printf("\r\n");
}

#if defined(BL618DG)
static const char *rfparam_dg_status(int ret)
{
    switch (ret) {
        case RFPARAM_DG_EMPTY:
            return "empty/no enabled slot";
        case RFPARAM_DG_PARITY:
            return "no parity-valid slot";
        case RFPARAM_DG_IO:
            return "read failed";
        case RFPARAM_DG_FORMAT:
            return "invalid record format";
        case RFPARAM_DG_CRC:
            return "CRC mismatch";
        case RFPARAM_DG_MEDIA:
            return "media unavailable";
        default:
            return "invalid argument";
    }
}

static const char *rfparam_dg_power_name(rfparam_bl618dg_power_type_t type)
{
    static const char *names[RFPARAM_DG_POWER_TYPE_MAX] = {
        "wf_5g_hp", "wf_5g_lp", "wf_2g_hp", "wf_2g_lp", "wfbz_hp", "wfbz_lp", "bz_hp", "bz_lp",
    };

    return names[type];
}

static int rfparam_dg_read_poweroffset(rfparam_bl618dg_power_type_t type, int8_t *value, uint8_t reload,
                                       const char **source)
{
    uint8_t slot = 0;
    int ret = RFPARAM_DG_MEDIA;
    rfparam_bl618dg_media_t media = rfparam_bl618dg_get_rf_param_media();

    *source = "unavailable";
    if (media == RFPARAM_BL618DG_MEDIA_FLASH_OTP) {
        *source = "flash otp";
        ret = rfparam_bl618dg_flash_otp_read_poweroffset(type, value, reload, &slot);
    } else if (media == RFPARAM_BL618DG_MEDIA_EFUSE) {
        *source = "efuse";
        ret = rfparam_bl618dg_efuse_read_poweroffset(type, value, reload, &slot);
    }
    if (ret == 0) {
        /* Allow a comma and a signed int8_t value for each entry. */
        char values[RFPARAM_BL618DG_TRIM_VALUE_COUNT * sizeof(",-128")] = { 0 };
        size_t used = 0;
        uint8_t count = rfparam_bl618dg_poweroffset_count(type);

        for (uint8_t i = 0; i < count; i++) {
            used += snprintf(values + used, sizeof(values) - used, "%s%d", i == 0 ? "" : ",", value[i]);
        }
        rfparam_printf("%s %s slot=%u loaded offsets=[%s] qdB\r\n",
                       *source, rfparam_dg_power_name(type), slot, values);
    } else {
        rfparam_printf("%s %s: %s; storage contribution=0\r\n", *source, rfparam_dg_power_name(type),
                       rfparam_dg_status(ret));
    }
    return ret;
}

static void rfparam_dg_expand_2g(int8_t value[14], const int8_t anchor[3])
{
    /* Interpolate channels 1–13, then extrapolate channel 14 by 12 MHz. */
    for (int i = 0; i < 14; i++) {
        int base = i < 6 ? 0 : 1;
        int step = (anchor[base + 1] - anchor[base]) * 100 / 6;
        int distance = i < 6 ? i : i - 6;

        if (i == 13) {
            base = 2;
            step = (anchor[2] - anchor[1]) * 100 / 5;
            distance = 2;
        }
        int num = step * distance;
        int result = anchor[base] + (num + (num >= 0 ? 50 : -50)) / 100;
        value[i] = result < -16 ? -16 : (result > 15 ? 15 : result);
    }
}

static int rfparam_dg_read_2g(rfparam_bl618dg_power_type_t type, int8_t value[14], uint8_t reload, const char **source)
{
    int8_t anchor[3];
    int ret = rfparam_dg_read_poweroffset(type, anchor, reload, source);

    if (ret == 0) {
        rfparam_dg_expand_2g(value, anchor);
    }
    return ret;
}

static int rfparam_read_hp_poweroffset(int8_t value[14], uint8_t reload, const char **source)
{
    return rfparam_dg_read_2g(RFPARAM_DG_WF_2G_HP, value, reload, source);
}

static int rfparam_read_lp_poweroffset(int8_t value[14], uint8_t reload, const char **source)
{
    return rfparam_dg_read_2g(RFPARAM_DG_WF_2G_LP, value, reload, source);
}

static int rfparam_read_capcode(uint8_t *value, uint8_t reload, const char **source)
{
    uint8_t slot = 0;
    int ret = rfparam_bl618dg_efuse_read_capcode(value, reload, &slot);

    *source = "efuse";
    if (ret == 0) {
        rfparam_printf("efuse capcode slot=%u loaded\r\n", slot);
    } else {
        rfparam_printf("efuse capcode: %s\r\n", rfparam_dg_status(ret));
    }
    return ret;
}

/* Signed qdB, in channel order. */
static int8_t board_wlan_2g_hp[RFTLV_MAXLEN_PWR_OFFSET];
static int8_t board_wlan_2g_lp[RFTLV_MAXLEN_PWR_OFFSET_LP];
/* 36–64, 100–144, 149–177, each in steps of 4. */
static int8_t board_wlan_5g_hp[RFTLV_MAXLEN_PWR_OFFSET_5G];
static int8_t board_wlan_5g_lp[RFTLV_MAXLEN_PWR_OFFSET_5G];
/* BLE DTM channels 5, 15, 23, 31, 37. */
static int8_t board_ble_2g_hp[RFTLV_MAXLEN_BLE_PWR_OFFSET];
static int8_t board_ble_2g_lp[RFTLV_MAXLEN_BLE_PWR_OFFSET];
static int8_t board_ble_bt_hp[RFTLV_MAXLEN_BLE_PWR_OFFSET];
static int8_t board_ble_bt_lp[RFTLV_MAXLEN_BLE_PWR_OFFSET];

#define BOARD_OFFSET(tlv, table) { tlv, sizeof(table), table }
static const struct {
    uint16_t tlv_type;
    uint8_t count;
    int8_t *values;
} board_poweroffset[RFPARAM_DG_POWER_TYPE_MAX] = {
    [RFPARAM_DG_WF_5G_HP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_5G, board_wlan_5g_hp),
    [RFPARAM_DG_WF_5G_LP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_5G_LP, board_wlan_5g_lp),
    [RFPARAM_DG_WF_2G_HP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET, board_wlan_2g_hp),
    [RFPARAM_DG_WF_2G_LP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_LP, board_wlan_2g_lp),
    [RFPARAM_DG_WFBZ_HP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_ANT_2G, board_ble_2g_hp),
    [RFPARAM_DG_WFBZ_LP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_ANT_2G_LP, board_ble_2g_lp),
    [RFPARAM_DG_BZ_HP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_ANT_BT, board_ble_bt_hp),
    [RFPARAM_DG_BZ_LP] = BOARD_OFFSET(RFTLV_TYPE_PWR_OFFSET_ANT_BT_LP, board_ble_bt_lp),
};
#undef BOARD_OFFSET
static uint8_t board_poweroffset_scale[RFPARAM_DG_POWER_TYPE_MAX];

/* Design §3.3 residual group index for each 20 MHz PHYRF table entry. */
static const uint8_t wlan_5g_residual_group[28] = {
    0, 1, 1, 1, 1, 1, 2, 2,
    3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 6,
    6, 6, 6, 6, 7, 7, 7, 7,
};

#define CHECK_BOARD_TABLE(field, table) \
    _Static_assert(sizeof(((struct wl_param_pwrcal_t *)0)->field) == sizeof(table), #field " size")
/* The binary PHY ABI reserves extra WLAN indices in the 2G fields. */
_Static_assert(sizeof(board_wlan_2g_hp) == 14 && sizeof(board_wlan_2g_lp) == 14,
               "WLAN 2G board tables must match the 14-channel residual expansion");
_Static_assert(sizeof(((struct wl_param_pwrcal_t *)0)->channel_pwrcomp_wlan) >= sizeof(board_wlan_2g_hp) &&
               sizeof(((struct wl_param_pwrcal_t *)0)->channel_lp_pwrcomp_wlan) >= sizeof(board_wlan_2g_lp),
               "WLAN 2G power table too small");
_Static_assert(sizeof(((struct wl_param_pwrcal_t *)0)->channel_5g_pwrcomp_wlan) == 8 ||
               sizeof(((struct wl_param_pwrcal_t *)0)->channel_5g_pwrcomp_wlan) == sizeof(board_wlan_5g_hp),
               "unsupported WLAN 5G table size");
CHECK_BOARD_TABLE(channel_5g_lp_pwrcomp_wlan, ((struct wl_param_pwrcal_t *)0)->channel_5g_pwrcomp_wlan);
_Static_assert(sizeof(wlan_5g_residual_group) == sizeof(board_wlan_5g_hp), "WLAN 5G mapping size");
CHECK_BOARD_TABLE(channel_pwrcomp_bz, board_ble_2g_hp);
CHECK_BOARD_TABLE(channel_lp_pwrcomp_bz, board_ble_2g_lp);
CHECK_BOARD_TABLE(channel_pwrcomp_bz_only, board_ble_bt_hp);
CHECK_BOARD_TABLE(channel_lp_pwrcomp_bz_only, board_ble_bt_lp);
#undef CHECK_BOARD_TABLE

static void rfparam_dg_apply_poweroffset(struct wl_param_pwrcal_t *pwrcal,
                                        rfparam_bl618dg_power_type_t type, const int8_t *values,
                                        uint8_t storage_scale)
{
    static const int8_t zero_offsets[8] = { 0 };
    int8_t wlan_2g[14];
    int8_t *table;
    size_t count;
    const uint8_t *group = NULL;

    if (values == NULL) {
        values = zero_offsets;
    }

    switch (type) {
        case RFPARAM_DG_WF_2G_HP:
        case RFPARAM_DG_WF_2G_LP:
            table = type == RFPARAM_DG_WF_2G_HP ? pwrcal->channel_pwrcomp_wlan : pwrcal->channel_lp_pwrcomp_wlan;
            rfparam_dg_expand_2g(wlan_2g, values);
            values = wlan_2g;
            count = sizeof(wlan_2g);
            break;
        case RFPARAM_DG_WF_5G_HP:
        case RFPARAM_DG_WF_5G_LP:
            table = type == RFPARAM_DG_WF_5G_HP ? pwrcal->channel_5g_pwrcomp_wlan : pwrcal->channel_5g_lp_pwrcomp_wlan;
            /* The legacy binary PHY ABI consumes eight groups directly. */
            if (sizeof(pwrcal->channel_5g_pwrcomp_wlan) == sizeof(zero_offsets)) {
                for (size_t i = 0; i < sizeof(zero_offsets); i++) {
                    table[i] = storage_scale * values[i];
                }
                return;
            }
            group = wlan_5g_residual_group;
            count = sizeof(wlan_5g_residual_group);
            break;
        case RFPARAM_DG_WFBZ_HP:
        case RFPARAM_DG_WFBZ_LP:
            table = type == RFPARAM_DG_WFBZ_HP ? pwrcal->channel_pwrcomp_bz : pwrcal->channel_lp_pwrcomp_bz;
            count = sizeof(pwrcal->channel_pwrcomp_bz);
            break;
        case RFPARAM_DG_BZ_HP:
        case RFPARAM_DG_BZ_LP:
            table = type == RFPARAM_DG_BZ_HP ? pwrcal->channel_pwrcomp_bz_only : pwrcal->channel_lp_pwrcomp_bz_only;
            count = sizeof(pwrcal->channel_pwrcomp_bz_only);
            break;
        default:
            return;
    }

    for (size_t i = 0; i < count; i++) {
        int effective = board_poweroffset_scale[type] * board_poweroffset[type].values[i] +
                        storage_scale * values[group ? group[i] : i];
        table[i] = effective < INT8_MIN ? INT8_MIN : (effective > INT8_MAX ? INT8_MAX : effective);
    }
}

void rfparam_bl618dg_apply_poweroffset(struct wl_param_pwrcal_t *pwrcal,
                                     rfparam_bl618dg_power_type_t type, const int8_t *values)
{
    rfparam_dg_apply_poweroffset(pwrcal, type, values, 1);
}

static bool rfparam_dg_load_board_offset(uint32_t base_addr, rfparam_bl618dg_power_type_t type)
{
    uint8_t encoded[RFTLV_MAXLEN_PWR_OFFSET_5G];
    int8_t *board = board_poweroffset[type].values;
    const size_t count = board_poweroffset[type].count;
    char label[32];

    snprintf(label, sizeof(label), "tlv %s pwr_offset", rfparam_dg_power_name(type));
    memset(board, 0, count);
    if (rfparam_tlv_get_exact(base_addr, board_poweroffset[type].tlv_type, count, encoded) <= 0) {
        rfparam_printf("%s missing or invalid; using zero\r\n", label);
        return false;
    }

    for (size_t i = 0; i < count; i++) {
        if (encoded[i] > INT8_MAX + 16) {
            rfparam_printf("%s out of range at entry %u; using zero\r\n", label, (unsigned)(i + 1));
            return false;
        }
    }
    for (size_t i = 0; i < count; i++) {
        board[i] = (int)encoded[i] - 16;
    }
    rfparam_array_printf(label, board, count, TYPE_INT8);
    return true;
}

static int rfparam_dg_load_poweroffset(uint32_t base_addr, struct wl_param_pwrcal_t *pwrcal)
{
    uint8_t mode[RFTLV_MAXLEN_PWR_MODE + 1] = { 0 };

    memset(board_poweroffset_scale, 0, sizeof(board_poweroffset_scale));
    if (rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_MODE, RFTLV_MAXLEN_PWR_MODE, mode) <= 0) {
        rfparam_printf("pwr_mode missing or invalid\r\n");
        return RFPARAM_ERR_PWR_MODE_NULL;
    }

    rfparam_printf("pwr_mode is %s\r\n", (const char *)mode);
    for (rfparam_bl618dg_power_type_t type = 0; type < RFPARAM_DG_POWER_TYPE_MAX; type++) {
        int8_t values[RFPARAM_BL618DG_TRIM_VALUE_COUNT] = { 0 };
        uint8_t storage_scale = 0;

        for (size_t i = 0; mode[i] != '\0'; i++) {
            if (mode[i] == 'B' || mode[i] == 'b') {
                int8_t storage[RFPARAM_BL618DG_TRIM_VALUE_COUNT] = { 0 };
                const char *source;

                if (rfparam_dg_read_poweroffset(type, storage, 1, &source) != 0) {
                    continue;
                }
                memcpy(values, storage, sizeof(values));
                if (mode[i] == 'B') {
                    storage_scale = 1;
                    board_poweroffset_scale[type] = 0;
                    break;
                }
                storage_scale++;
            } else if (mode[i] == 'F' || mode[i] == 'f') {
                if (!rfparam_dg_load_board_offset(base_addr, type)) {
                    continue;
                }
                if (mode[i] == 'F') {
                    storage_scale = 0;
                    board_poweroffset_scale[type] = 1;
                    break;
                }
                board_poweroffset_scale[type]++;
            }
        }
        rfparam_dg_apply_poweroffset(pwrcal, type, values, storage_scale);
    }
    return RFPARAM_SUSS;
}
#endif

/****************************************************************************/ /**
 * @brief  get wifi power offset by mode option
 *
 * @param  base_addr: rftlv base addr
 *         pwr_offset:return value
 *
 * @return RFPARAM_SUSS is suss , other is err
 *
*******************************************************************************/
int32_t rfparam_get_wlan_pwroffset_with_option(uint32_t base_addr, int8_t pwr_offset[14], uint8_t reload)
{
    uint8_t pwrmode[RFTLV_MAXLEN_PWR_MODE + 1] = { 0 };
    int8_t pwroffset_tmp[RFTLV_MAXLEN_PWR_OFFSET] = { 0 };

#if defined(BL618DG)
    memset(pwr_offset, 0, 14);
#endif

    /* pwr_offset_mode */
    if (rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_MODE, RFTLV_MAXLEN_PWR_MODE, pwrmode) > 0) {
        rfparam_printf("pwr_mode is %s\r\n", pwrmode);
    } else {
        rfparam_printf("pwr_mode null\r\n");
        return RFPARAM_ERR_PWR_MODE_NULL;
    }

    for (int i = 0; i < RFTLV_MAXLEN_PWR_MODE; i++) {
        switch (pwrmode[i]) {
            /* read pwr offset from efuse */
            case 'B':
            case 'b': {
#if defined(BL616CL) || defined(BL602P) || defined(BL618DG)
                const char *source = "unavailable";
                int read_ret = rfparam_read_hp_poweroffset(pwroffset_tmp, reload, &source);
#else
                const char *source = "efuse";
                int read_ret = mfg_media_read_hp_poweroffset_with_lock(pwroffset_tmp, reload);
#endif
                if (read_ret == 0) {
                    char label[40];
                    snprintf(label, sizeof(label), "%s wlan pwr_offset", source);
                    rfparam_array_printf(label, pwroffset_tmp, sizeof(pwroffset_tmp), TYPE_INT8);
                    if ('B' == pwrmode[i]) {
                        memcpy(pwr_offset, pwroffset_tmp, sizeof(pwroffset_tmp));
                        return RFPARAM_SUSS;
                    } else if ('b' == pwrmode[i]) {
                        for (int i = 0; i < sizeof(pwroffset_tmp); i++) {
                            pwr_offset[i] += pwroffset_tmp[i];
                        }
                    }
                } else {
                    rfparam_printf("no wlan pwr_offset in %s\r\n", source);
                }

            } break;

            /* read pwr offset from rftlv */
            case 'F':
            case 'f': {
                if (rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_OFFSET, RFTLV_MAXLEN_PWR_OFFSET, pwroffset_tmp) > 0) {
                    for (int i = 0; i < 14; i++) {
                        pwroffset_tmp[i] -= 16;
                    }
                    rfparam_array_printf((char *)"tlv wlan pwr_offset", pwroffset_tmp, sizeof(pwroffset_tmp),
                                         TYPE_INT8);
                    if ('F' == pwrmode[i]) {
                        memcpy(pwr_offset, pwroffset_tmp, sizeof(pwroffset_tmp));
                        return RFPARAM_SUSS;
                    } else if ('f' == pwrmode[i]) {
                        for (int i = 0; i < sizeof(pwroffset_tmp); i++) {
                            pwr_offset[i] += pwroffset_tmp[i];
                        }
                    }
                } else {
                    rfparam_printf("tlv pwr_offset null\r\n");
                }
            } break;

            default: {
                rfparam_printf("not support mode\r\n");
            }
        }
    }

    return RFPARAM_SUSS;
}

/****************************************************************************/ /**
 * @brief  get wifi power offset by mode option
 *
 * @param  base_addr: rftlv base addr
 *         pwr_offset:return value
 *
 * @return RFPARAM_SUSS is suss , other is err
 *
*******************************************************************************/
int32_t rfparam_get_wlan_pwroffset_lp_with_option(uint32_t base_addr, int8_t pwr_offset[14], uint8_t reload)
{
    uint8_t pwrmode[RFTLV_MAXLEN_PWR_MODE + 1] = { 0 };
    int8_t pwroffset_tmp[RFTLV_MAXLEN_PWR_OFFSET] = { 0 };

#if defined(BL618DG)
    memset(pwr_offset, 0, 14);
#endif

    /* pwr_offset_mode */
    if (rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_MODE, RFTLV_MAXLEN_PWR_MODE, pwrmode) > 0) {
    } else {
        return RFPARAM_ERR_PWR_MODE_NULL;
    }

    for (int i = 0; i < RFTLV_MAXLEN_PWR_MODE; i++) {
        switch (pwrmode[i]) {
            /* read pwr offset from efuse */
            case 'B':
            case 'b': {
#if defined(BL616CL) || defined(BL602P) || defined(BL618DG)
                const char *source = "unavailable";
                int read_ret = rfparam_read_lp_poweroffset(pwroffset_tmp, reload, &source);
#else
                const char *source = "efuse";
                int read_ret = mfg_media_read_lp_poweroffset_with_lock(pwroffset_tmp, reload);
#endif
                if (read_ret == 0) {
                    char label[40];
                    snprintf(label, sizeof(label), "%s wlan lp pwr_offset", source);
                    rfparam_array_printf(label, pwroffset_tmp, sizeof(pwroffset_tmp), TYPE_INT8);
                    if ('B' == pwrmode[i]) {
                        memcpy(pwr_offset, pwroffset_tmp, sizeof(pwroffset_tmp));
                        return RFPARAM_SUSS;
                    } else if ('b' == pwrmode[i]) {
                        for (int i = 0; i < sizeof(pwroffset_tmp); i++) {
                            pwr_offset[i] += pwroffset_tmp[i];
                        }
                    }
                } else {
                    rfparam_printf("no wlan lp pwr_offset in %s\r\n", source);
                }

            } break;

            /* read pwr offset from rftlv */
            case 'F':
            case 'f': {
                if (rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_OFFSET_LP, RFTLV_MAXLEN_PWR_OFFSET_LP, pwroffset_tmp) >
                    0) {
                    for (int i = 0; i < 14; i++) {
                        pwroffset_tmp[i] -= 16;
                    }
                    rfparam_array_printf((char *)"tlv wlan lp pwr_offset", pwroffset_tmp, sizeof(pwroffset_tmp),
                                         TYPE_INT8);
                    if ('F' == pwrmode[i]) {
                        memcpy(pwr_offset, pwroffset_tmp, sizeof(pwroffset_tmp));
                        return RFPARAM_SUSS;
                    } else if ('f' == pwrmode[i]) {
                        for (int i = 0; i < sizeof(pwroffset_tmp); i++) {
                            pwr_offset[i] += pwroffset_tmp[i];
                        }
                    }
                } else {
                    rfparam_printf("tlv lp pwr_offset null\r\n");
                }
            } break;

            default: {
                rfparam_printf("not support mode\r\n");
            }
        }
    }

    return RFPARAM_SUSS;
}

/****************************************************************************/ /**
 * @brief  get bz power offset by mode option
 *
 * @param  base_addr: rftlv base addr
 *         pwr_offset:return value
 *
 * @return RFPARAM_SUSS is suss , other is err
 *
*******************************************************************************/
int32_t rfparam_get_bz_pwroffset_with_option(uint32_t base_addr, int8_t pwr_offset[5], uint8_t reload)
{
    uint8_t pwrmode[RFTLV_MAXLEN_PWR_MODE + 1] = { 0 };
    int8_t pwroffset_tmp[RFTLV_MAXLEN_BLE_PWR_OFFSET] = { 0 };

#if defined(BL618DG)
    memset(pwr_offset, 0, 5);
#endif

    /* pwr_offset_mode */
    if (rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_MODE, RFTLV_MAXLEN_PWR_MODE, pwrmode) > 0) {
    } else {
        return RFPARAM_ERR_PWR_MODE_NULL;
    }

    for (int i = 0; i < RFTLV_MAXLEN_PWR_MODE; i++) {
        switch (pwrmode[i]) {
            /* read pwr offset from efuse */
            case 'B':
            case 'b': {
#if defined(BL618DG)
                const char *source = "unavailable";
                int read_ret = rfparam_dg_read_poweroffset(RFPARAM_DG_WFBZ_HP, pwroffset_tmp, reload, &source);
#elif defined(BL616CL) || defined(BL602P)
                const char *source = "unavailable";
                int read_ret = rfparam_read_bz_poweroffset(pwroffset_tmp, reload, &source);
#else
                const char *source = "efuse";
                int read_ret = mfg_media_read_bz_poweroffset_with_lock(pwroffset_tmp, reload);
#endif
                if (read_ret == 0) {
                    char label[40];
                    snprintf(label, sizeof(label), "%s bz pwr_offset", source);
                    rfparam_array_printf(label, pwroffset_tmp, sizeof(pwroffset_tmp), TYPE_INT8);
                    if ('B' == pwrmode[i]) {
                        memcpy(pwr_offset, pwroffset_tmp, sizeof(pwroffset_tmp));
                        return RFPARAM_SUSS;
                    } else if ('b' == pwrmode[i]) {
                        for (int i = 0; i < RFTLV_MAXLEN_BLE_PWR_OFFSET; i++) {
                            pwr_offset[i] += pwroffset_tmp[i];
                        }
                    }
                } else {
                    rfparam_printf("no bz pwr_offset in %s\r\n", source);
                }

            } break;

            /* read pwr offset from rftlv */
            case 'F':
            case 'f': {
#if defined(BL618DG)
                int read_ret = rfparam_tlv_get_exact(base_addr, RFTLV_TYPE_PWR_OFFSET_ANT_2G,
                                                    sizeof(pwroffset_tmp), pwroffset_tmp);
#else
                int read_ret = rfparam_tlv_get(base_addr, RFTLV_TYPE_PWR_OFFSET_BLE, sizeof(pwroffset_tmp), pwroffset_tmp);
#endif
                if (read_ret > 0) {
                    for (int i = 0; i < RFTLV_MAXLEN_BLE_PWR_OFFSET; i++) {
                        pwroffset_tmp[i] -= 16;
                    }
                    rfparam_array_printf((char *)"tlv bz pwr_offset", pwroffset_tmp, sizeof(pwroffset_tmp), TYPE_INT8);
                    if ('F' == pwrmode[i]) {
                        memcpy(pwr_offset, pwroffset_tmp, sizeof(pwroffset_tmp));
                        return RFPARAM_SUSS;
                    } else if ('f' == pwrmode[i]) {
                        for (int i = 0; i < RFTLV_MAXLEN_BLE_PWR_OFFSET; i++) {
                            pwr_offset[i] += pwroffset_tmp[i];
                        }
                    }
                } else {
                    rfparam_printf("tlv pwr_offset null\r\n");
                }
            } break;

            default: {
                rfparam_printf("not support mode\r\n");
            }
        }
    }

    return RFPARAM_SUSS;
}

/****************************************************************************/ /**
 * @brief  get cap code by mode option
 *
 * @param  base_addr: rftlv base addr
 *         capcode_in,capcode_out:return value
 *
 * @return RFPARAM_SUSS is suss , other is err
 *
*******************************************************************************/
int32_t rfparam_get_cap_code_with_option(uint32_t base_addr, uint8_t *capcode_in, uint8_t *capcode_out, uint8_t reload)
{
    uint8_t capmode[RFTLV_MAXLEN_XTAL_MODE + 1] = { 0 };
    // uint8_t capcode[RFTLV_MAXLEN_XTAL/4]={0};
    uint8_t tmp_buf[32];

    if (rfparam_tlv_get(base_addr, RFTLV_TYPE_XTAL_MODE, RFTLV_MAXLEN_XTAL_MODE, capmode) > 0) {
        rfparam_printf("capcode mode is %s\r\n", capmode);
    } else {
        rfparam_printf("capcode mode null\r\n");
        return RFPARAM_ERR_CAP_CODE_MODE_NULL;
    }

    for (int i = 0; i < RFTLV_MAXLEN_XTAL_MODE; i++) {
        switch (capmode[i]) {
            case 'F': {
                if (rfparam_tlv_get(base_addr, RFTLV_TYPE_XTAL, RFTLV_MAXLEN_XTAL, tmp_buf) > 0) {
                    *capcode_in = tmp_buf[0];
                    *capcode_out = tmp_buf[4];
                    rfparam_printf("tlv capcode_in %d,capcode_out %d\r\n", *capcode_in, *capcode_out);
                    return RFPARAM_SUSS;
                } else {
                    rfparam_printf("tlv capcode null\r\n");
                }
            } break;
            case 'M': {
#if defined(BL616CL) || defined(BL602P) || defined(BL618DG)
                const char *source = "unavailable";
                int read_ret = rfparam_read_capcode(capcode_in, reload, &source);
#else
                const char *source = "efuse";
                int read_ret = mfg_media_read_xtal_capcode_with_lock(capcode_in, reload);
#endif
                if (read_ret == 0) {
                    *capcode_out = *capcode_in;
                    rfparam_printf("%s capcode_in %d,capcode_out %d\r\n", source, *capcode_in, *capcode_out);
                    return RFPARAM_SUSS;
                } else {
                    rfparam_printf("no capcode in %s\r\n", source);
                }
            } break;
            default: {
                rfparam_printf("not support mode\r\n");
            }
        }
    }

    return RFPARAM_SUSS;
}

void rfparam_get_capcode(uint8_t *capcode_in, uint8_t *capcode_out)
{
    *capcode_in = *capcode_out = AON_Get_Xtal_CapCode();
}

void rfparam_set_capcode(uint8_t capcode_in, uint8_t capcode_out)
{
    uint32_t tmpVal = 0;
#if defined(BL616CL) || defined(BL602P) || defined(BL618DG)
    tmpVal = BL_RD_REG(AON_BASE, AON_XTAL_CORE0);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, AON_XTAL_CAPCODE_IN_AON, capcode_in);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, AON_XTAL_CAPCODE_OUT_AON, capcode_out);
    BL_WR_REG(AON_BASE, AON_XTAL_CORE0, tmpVal);
#elif defined(BL616)
    tmpVal = BL_RD_REG(AON_BASE, AON_XTAL_CFG);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, AON_XTAL_CAPCODE_IN_AON, capcode_in);
    tmpVal = BL_SET_REG_BITS_VAL(tmpVal, AON_XTAL_CAPCODE_OUT_AON, capcode_out);
    BL_WR_REG(AON_BASE, AON_XTAL_CFG, tmpVal);
#endif

    //arch_delay_us(100);

    //return SUCCESS;

    //AON_Set_Xtal_CapCode(capcode_in, capcode_out);
}

/****************************************************************************/ /**
 * @brief  rfparam_load
 *
 * @param  rf_para:   param return
 *
 * @return RFPARAM_SUSS is suss, other is err
 *
*******************************************************************************/
__attribute__((weak)) int8_t rfparam_load(struct wl_param_t *param)
{
    uint8_t tmp_buf[32] = { 0 };

#ifdef CONFIG_RFPARAM_TLV_FIXED_ADDRESS

    if (((uint32_t)rfparam_load & RFPARAM_TLV_BASE_ADDR_MASK) ==
        (RFPARAM_TLV_BASE_ADDR_RAM_CACHE & RFPARAM_TLV_BASE_ADDR_MASK)) {
        g_tlv_base_addr = RFPARAM_TLV_BASE_ADDR_RAM_CACHE;
    } else if (((uint32_t)rfparam_load & RFPARAM_TLV_BASE_ADDR_MASK) ==
               (RFPARAM_TLV_BASE_ADDR_RAM_NO_CACHE & RFPARAM_TLV_BASE_ADDR_MASK)) {
        g_tlv_base_addr = RFPARAM_TLV_BASE_ADDR_RAM_NO_CACHE;
    } else if (((uint32_t)rfparam_load & RFPARAM_TLV_BASE_ADDR_MASK) ==
               (RFPARAM_TLV_BASE_ADDR_XIP_FLASH & RFPARAM_TLV_BASE_ADDR_MASK)) {
        g_tlv_base_addr = RFPARAM_TLV_BASE_ADDR_XIP_FLASH;
    } else {
        rfparam_printf("ERROR: No tlv address found!\r\n");
        return RFPARAM_ERR_TLV_BASE_ADDR;
    }
#else

    extern uint32_t _ld_symbol_rftlv_address;
    g_tlv_base_addr = (uint32_t)(uintptr_t)&_ld_symbol_rftlv_address;
#endif

    rfparam_printf("RF_PARAM TLV ADDRESS: 0x%08X\r\n", g_tlv_base_addr);

    if (param == NULL) {
        return RFPARAM_ERR_PARAM_CHECK;
    }

#if defined(BL618DG)
    memset(&param->pwrcal, 0, sizeof(param->pwrcal));
    rfparam_printf("power tables initialized to 0 before loading\r\n");
    int ret = rfparam_dg_load_poweroffset(g_tlv_base_addr, &param->pwrcal);
    if (ret != RFPARAM_SUSS) {
        return ret;
    }
#else
    /* Load power offsets using the legacy TLV source mode. */
    if (RFPARAM_SUSS ==
        rfparam_get_wlan_pwroffset_with_option(g_tlv_base_addr, param->pwrcal.channel_pwrcomp_wlan, 1)) {
        rfparam_array_printf((char *)"wlan pwr_offset", (void *)param->pwrcal.channel_pwrcomp_wlan,
                             sizeof(param->pwrcal.channel_pwrcomp_wlan), TYPE_INT8);
    } else {
        rfparam_printf("wlan pwr_offset err\r\n");
        return RFPARAM_ERR_PWR_OFFSET_NULL;
    }

    if (RFPARAM_SUSS ==
        rfparam_get_wlan_pwroffset_lp_with_option(g_tlv_base_addr, param->pwrcal.channel_lp_pwrcomp_wlan, 1)) {
        rfparam_array_printf((char *)"wlan lp pwr_offset", (void *)param->pwrcal.channel_lp_pwrcomp_wlan,
                             sizeof(param->pwrcal.channel_lp_pwrcomp_wlan), TYPE_INT8);
    } else {
        rfparam_printf("wlan lp pwr_offset err\r\n");
        return RFPARAM_ERR_PWR_OFFSET_NULL;
    }

    if (RFPARAM_SUSS == rfparam_get_bz_pwroffset_with_option(g_tlv_base_addr, param->pwrcal.channel_pwrcomp_bz, 1)) {
        rfparam_array_printf((char *)"bz pwr_offset", (void *)param->pwrcal.channel_pwrcomp_bz,
                             sizeof(param->pwrcal.channel_pwrcomp_bz), TYPE_INT8);
    } else {
        rfparam_printf("bz pwr_offset err\r\n");
        return RFPARAM_ERR_PWR_OFFSET_NULL;
    }

#endif

    /* pwr table */
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11B, RFTLV_MAXLEN_PWR_TABLE_11B, tmp_buf) > 0) {
        memcpy(param->pwrtarget.pwr_11b, tmp_buf, sizeof(param->pwrtarget.pwr_11b));

        rfparam_array_printf((char *)"pwr_11b", (void *)param->pwrtarget.pwr_11b, sizeof(param->pwrtarget.pwr_11b),
                             TYPE_INT8);
    } else {
        rfparam_printf("pwr_11b null\r\n");
        return RFPARAM_ERR_PWR_11B_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11G, RFTLV_MAXLEN_PWR_TABLE_11G, tmp_buf) > 0) {
        memcpy(param->pwrtarget.pwr_11g, tmp_buf, sizeof(param->pwrtarget.pwr_11g));
        rfparam_array_printf((char *)"pwr_11g", (void *)param->pwrtarget.pwr_11g, sizeof(param->pwrtarget.pwr_11g),
                             TYPE_INT8);
    } else {
        rfparam_printf("pwr_11g null\r\n");
        return RFPARAM_ERR_PWR_11G_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11N, RFTLV_MAXLEN_PWR_TABLE_11N, tmp_buf) > 0) {
        memcpy(param->pwrtarget.pwr_11n_ht20, tmp_buf, sizeof(param->pwrtarget.pwr_11n_ht20));
        rfparam_array_printf((char *)"pwr_11n_ht20", (void *)param->pwrtarget.pwr_11n_ht20,
                             sizeof(param->pwrtarget.pwr_11n_ht20), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11n_ht20 null\r\n");
        return RFPARAM_ERR_PWR_11N_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11N_HT40, RFTLV_MAXLEN_PWR_TABLE_11N_HT40, tmp_buf) > 0) {
        memcpy(param->pwrtarget.pwr_11n_ht40, tmp_buf, sizeof(param->pwrtarget.pwr_11n_ht40));
        rfparam_array_printf((char *)"pwr_11n_ht40", (void *)param->pwrtarget.pwr_11n_ht40,
                             sizeof(param->pwrtarget.pwr_11n_ht40), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11n_ht40 null\r\n");
        return RFPARAM_ERR_PWR_11N_HT40_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11AC_VHT20, RFTLV_MAXLEN_PWR_TABLE_11AC_VHT20, tmp_buf) >
        0) {
        memcpy(param->pwrtarget.pwr_11ac_vht20, tmp_buf, sizeof(param->pwrtarget.pwr_11ac_vht20));
        rfparam_array_printf((char *)"pwr_11ac_vht20", (void *)param->pwrtarget.pwr_11ac_vht20,
                             sizeof(param->pwrtarget.pwr_11ac_vht20), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11ac_vht20 null\r\n");
        return RFPARAM_ERR_PWR_11AC_VHT20_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11AC_VHT40, RFTLV_MAXLEN_PWR_TABLE_11AC_VHT40, tmp_buf) >
        0) {
        memcpy(param->pwrtarget.pwr_11ac_vht40, tmp_buf, sizeof(param->pwrtarget.pwr_11ac_vht40));
        rfparam_array_printf((char *)"pwr_11ac_vht40", (void *)param->pwrtarget.pwr_11ac_vht40,
                             sizeof(param->pwrtarget.pwr_11ac_vht40), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11ac_vht40 null\r\n");
        return RFPARAM_ERR_PWR_11AC_VHT40_NULL;
    }
#if defined(BL618DG)
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11AC_VHT80, RFTLV_MAXLEN_PWR_TABLE_11AC_VHT80, tmp_buf) >
        0) {
        memcpy(param->pwrtarget.pwr_11ac_vht80, tmp_buf, sizeof(param->pwrtarget.pwr_11ac_vht80));
        rfparam_array_printf((char *)"pwr_11ac_vht80", (void *)param->pwrtarget.pwr_11ac_vht80,
                             sizeof(param->pwrtarget.pwr_11ac_vht80), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11ac_vht80 null\r\n");
        return RFPARAM_ERR_PWR_11AC_VHT80_NULL;
    }
#endif
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11AX_HE20, RFTLV_MAXLEN_PWR_TABLE_11AX_HE20, tmp_buf) >
        0) {
        memcpy(param->pwrtarget.pwr_11ax_he20, tmp_buf, sizeof(param->pwrtarget.pwr_11ax_he20));
        rfparam_array_printf((char *)"pwr_11ax_he20", (void *)param->pwrtarget.pwr_11ax_he20,
                             sizeof(param->pwrtarget.pwr_11ax_he20), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11ax_he20 null\r\n");
        return RFPARAM_ERR_PWR_11AX_HE20_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11AX_HE40, RFTLV_MAXLEN_PWR_TABLE_11AX_HE40, tmp_buf) >
        0) {
        memcpy(param->pwrtarget.pwr_11ax_he40, tmp_buf, sizeof(param->pwrtarget.pwr_11ax_he40));
        rfparam_array_printf((char *)"pwr_11ax_he40", (void *)param->pwrtarget.pwr_11ax_he40,
                             sizeof(param->pwrtarget.pwr_11ax_he40), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11ax_he40 null\r\n");
        return RFPARAM_ERR_PWR_11AX_HE40_NULL;
    }
#if defined(BL618DG)
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_11AX_HE80, RFTLV_MAXLEN_PWR_TABLE_11AX_HE80, tmp_buf) >
        0) {
        memcpy(param->pwrtarget.pwr_11ax_he80, tmp_buf, sizeof(param->pwrtarget.pwr_11ax_he80));
        rfparam_array_printf((char *)"pwr_11ax_he80", (void *)param->pwrtarget.pwr_11ax_he80,
                             sizeof(param->pwrtarget.pwr_11ax_he80), TYPE_INT8);
    } else {
        rfparam_printf("pwr_11ax_he80 null\r\n");
        return RFPARAM_ERR_PWR_11AX_HE80_NULL;
    }
#endif
#if 0
    if (rfparam_tlv_get(g_tlv_base_addr,RFTLV_TYPE_PWR_TABLE_11AX_HE160, RFTLV_MAXLEN_PWR_TABLE_11AX_HE160, tmp_buf) > 0) {
        memcpy(param->pwrtarget.pwr_11ax_he160,tmp_buf,sizeof(param->pwrtarget.pwr_11ax_he160));
        rfparam_array_printf((char *)"pwr_11ax_he160",(void *)param->pwrtarget.pwr_11ax_he160,sizeof(param->pwrtarget.pwr_11ax_he160),TYPE_INT8);
    }else{
    	rfparam_printf("pwr_11ax_he160 null\r\n");
    	return RFPARAM_ERR_PWR_11AX_HE160_NULL;
    }
#endif
    /* capcode */
    if (RFPARAM_SUSS ==
        rfparam_get_cap_code_with_option(g_tlv_base_addr, &param->xtalcapcode_in, &param->xtalcapcode_out, 1)) {
        rfparam_printf("capcode_in %d,capcode_out %d\r\n", param->xtalcapcode_in, param->xtalcapcode_out);
    } else {
        rfparam_printf("capcode err\r\n");
    }

    /*tcal*/
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_EN_TCAL, RFTLV_MAXLEN_EN_TCAL, tmp_buf) > 0) {
        param->tcal.en_tcal = tmp_buf[0];
        rfparam_printf("tcal.en_tcal = %d\r\n", (int)param->tcal.en_tcal);
    } else {
        rfparam_printf("tcal.en_tcal null\r\n");
        return RFPARAM_ERR_TCAL_EN_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_LINEAR_OR_FOLLOW, RFTLV_MAXLEN_LINEAR_OR_FOLLOW, tmp_buf) > 0) {
        param->tcal.linear_or_follow = tmp_buf[0];
        rfparam_printf("tcal.linear_or_follow = %d\r\n", (int)param->tcal.linear_or_follow);
    } else {
        rfparam_printf("tcal.linear_or_follow null\r\n");
        return RFPARAM_ERR_TCAL_LINEAR_OR_FOLLOW_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_TCHANNELS, RFTLV_MAXLEN_TCHANNELS, tmp_buf) > 0) {
        for (int i = 0; i < RFTLV_MAXLEN_TCHANNELS / 2; i++) {
            param->tcal.Tchannels[i] = tmp_buf[i * 2] | (tmp_buf[i * 2 + 1] << 8);
        }
        rfparam_array_printf((char *)"tcal.Tchannels", (void *)param->tcal.Tchannels, sizeof(param->tcal.Tchannels) / 2,
                             TYPE_UINT16);
    } else {
        rfparam_printf("tcal.Tchannels null\r\n");
        return RFPARAM_ERR_TCAL_CHANNELS_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_TCHANNEL_OS, RFTLV_MAXLEN_TCHANNEL_OS, tmp_buf) > 0) {
        for (int i = 0; i < RFTLV_MAXLEN_TCHANNEL_OS / 2; i++) {
            param->tcal.Tchannel_os[i] = tmp_buf[i * 2] | (tmp_buf[i * 2 + 1] << 8);
        }
        rfparam_array_printf((char *)"tcal.Tchannel_os", (void *)param->tcal.Tchannel_os,
                             sizeof(param->tcal.Tchannel_os) / 2, TYPE_INT16);
    } else {
        rfparam_printf("tcal.Tchannel_os null\r\n");
        return RFPARAM_ERR_TCAL_CHANNEL_OS_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_TCHANNEL_OS_LOW, RFTLV_MAXLEN_TCHANNEL_OS_LOW, tmp_buf) > 0) {
        for (int i = 0; i < RFTLV_MAXLEN_TCHANNEL_OS_LOW / 2; i++) {
            param->tcal.Tchannel_os_low[i] = tmp_buf[i * 2] | (tmp_buf[i * 2 + 1] << 8);
        }
        rfparam_array_printf((char *)"tcal.Tchannel_os_low", (void *)param->tcal.Tchannel_os_low,
                             sizeof(param->tcal.Tchannel_os_low) / 2, TYPE_INT16);
    } else {
        rfparam_printf("tcal.Tchannel_os_low null\r\n");
        return RFPARAM_ERR_TCAL_CHANNEL_OS_LOW_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_TROOM_OS, RFTLV_MAXLEN_TROOM_OS, tmp_buf) > 0) {
        param->tcal.Troom_os = (tmp_buf[0] | (tmp_buf[1] << 8)) - 256;
        rfparam_printf("tcal.Troom_os = %d\r\n", (int)param->tcal.Troom_os);
    } else {
        rfparam_printf("tcal.Troom_os null\r\n");
        return RFPARAM_ERR_TCAL_ROOM_OS_NULL;
    }

    /*ble*/
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_BLE, RFTLV_MAXLEN_PWR_TABLE_BLE, tmp_buf) > 0) {
        param->pwrtarget.pwr_ble = (int8_t)(tmp_buf[0] | (tmp_buf[1] << 8) | (tmp_buf[2] << 16) | (tmp_buf[3] << 24));
        if ((uint8_t)param->pwrtarget.pwr_ble > 128) {
            param->pwrtarget.pwr_ble -= 256;
        }

        rfparam_printf("pwr_ble = %d \r\n", (int)param->pwrtarget.pwr_ble);

    } else {
        rfparam_printf("pwr_ble null\r\n");
        return RFPARAM_ERR_PWR_BLE_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_BT, RFTLV_MAXLEN_PWR_TABLE_BT, tmp_buf) > 0) {
        for (uint32_t i = 0; i < 3; i++) {
            param->pwrtarget.pwr_bt[i] = (int8_t)(tmp_buf[i * 4] | (tmp_buf[i * 4 + 1] << 8) |
                                                  (tmp_buf[i * 4 + 2] << 16) | (tmp_buf[i * 4 + 3] << 24));
            if ((uint8_t)param->pwrtarget.pwr_bt[i] > 128) {
                param->pwrtarget.pwr_bt[i] -= 256;
            }
        }

        rfparam_array_printf((char *)"pwr_bt", (void *)param->pwrtarget.pwr_bt, sizeof(param->pwrtarget.pwr_bt),
                             TYPE_INT8);

    } else {
        rfparam_printf("pwr_bt null\r\n");
        return RFPARAM_ERR_PWR_BT_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_PWR_TABLE_ZIGBEE, RFTLV_MAXLEN_PWR_TBALE_ZIGBEE, tmp_buf) > 0) {
        param->pwrtarget.pwr_zigbee =
            (int8_t)(tmp_buf[0] | (tmp_buf[1] << 8) | (tmp_buf[2] << 16) | (tmp_buf[3] << 24));
        if ((uint8_t)param->pwrtarget.pwr_zigbee > 128) {
            param->pwrtarget.pwr_zigbee -= 256;
        }
        rfparam_printf("pwr_zigbee = %d \r\n", (int)param->pwrtarget.pwr_zigbee);

    } else {
        rfparam_printf("pwr_zigbee null\r\n");
        return RFPARAM_ERR_PWR_ZIGBEE_NULL;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_COUNTRY_CODE, RFTLV_MAXLEN_COUNTRY_CODE, tmp_buf) > 0) {
        // param->country_code = (int8_t)(tmp_buf[0] | (tmp_buf[1] << 8));
        // rfparam_printf("country_code = %d \r\n", (int)param->country_code);
        if ((tmp_buf[0] >= 65) && (tmp_buf[1] >= 65) && (tmp_buf[0] <= 90) && (tmp_buf[1] <= 90)) {
            param->country_code = (tmp_buf[0] | (tmp_buf[1] << 8));
            rfparam_printf("country_code = %c%c \r\n", tmp_buf[0], tmp_buf[1]);
        } else if ((tmp_buf[0] >= 48) && (tmp_buf[1] >= 48) && (tmp_buf[0] <= 57) && (tmp_buf[1] <= 57)) {
            param->country_code = (tmp_buf[0] | (tmp_buf[1] << 8));
            rfparam_printf("country_code = %c%c \r\n", tmp_buf[0], tmp_buf[1]);
        } else {
            param->country_code = (tmp_buf[0] | (tmp_buf[1] << 8));
            rfparam_printf("country_code = %d \r\n", (int)param->country_code);
        }
    } else {
        rfparam_printf("country_code null\r\n");
        return RFPARAM_ERR_COUNTRY_CODE_NULL;
    }

    /* tcap_cal */
    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_EN_TCAPCAL, RFTLV_MAXLEN_EN_TCAPCAL, tmp_buf) > 0) {
        param->tcap.en_tcap = tmp_buf[0];
        rfparam_printf("en_tcap = %d \r\n", (int)param->tcap.en_tcap);

    } else {
        rfparam_printf("en_tcap Null\r\n");
        //return RFPARAM_ERR_EN_TCAP;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_TCAP_TSEN, RFTLV_MAXLEN_TCAP_TSEN, tmp_buf) > 0) {
        for (int i = 0; i < RFTLV_MAXLEN_TCAP_TSEN; i++) {
            param->tcap.tcap_tsen[i] = tmp_buf[i];
        }
        rfparam_array_printf((char *)"tcap_tsen", param->tcap.tcap_tsen, RFTLV_MAXLEN_TCAP_TSEN, TYPE_INT8);

    } else {
        rfparam_printf("tcal_tsen Null\r\n");
        //return RFPARAM_ERR_TCAP_TSEN;
    }

    if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_TCAP_CAPCODE, RFTLV_MAXLEN_TCAP_CAPCODE, tmp_buf) > 0) {
        for (int i = 0; i < RFTLV_MAXLEN_TCAP_CAPCODE; i++) {
            param->tcap.tcap_cap[i] = tmp_buf[i];
        }
        rfparam_array_printf((char *)"tcap_cap", param->tcap.tcap_cap, RFTLV_MAXLEN_TCAP_CAPCODE, TYPE_INT8);

    } else {
        rfparam_printf("tcap_cap Null\r\n");
        //return RFPARAM_ERR_TCAP_CAP;
    }

    for (int i = 0; i < NUM_WLAN_CHANNELS; i++) {
        if (rfparam_tlv_get(g_tlv_base_addr, RFTLV_TYPE_POWER_LIMIT_2G_EXT_CH1 + i, RFTLV_MAXLEN_PWR_LIMIT_EXT,
                            tmp_buf) > 0) {
            param->pwrlim[i].en = 1;
            param->pwrlim[i].b_dsss = tmp_buf[0];
            param->pwrlim[i].b_cck = tmp_buf[1];
            param->pwrlim[i].g = tmp_buf[2];
            param->pwrlim[i].n20 = tmp_buf[3];
#if defined(BL618DG)
            param->pwrlim[i].ac20 = tmp_buf[4];
#endif
            param->pwrlim[i].ax20 = tmp_buf[5];
            param->pwrlim[i].n40 = tmp_buf[6];
#if defined(BL618DG)
            param->pwrlim[i].ac40 = tmp_buf[7];
#endif
            param->pwrlim[i].ax40 = tmp_buf[8];
#if defined(BL618DG)
            param->pwrlim[i].ac80 = tmp_buf[9];
            param->pwrlim[i].ax80 = tmp_buf[10];
#endif

            rfparam_printf("pwr_limit channel %d:%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\r\n", i + 1, tmp_buf[0],
                           tmp_buf[1], tmp_buf[2], tmp_buf[3], tmp_buf[4], tmp_buf[5], tmp_buf[6], tmp_buf[7],
                           tmp_buf[8], tmp_buf[9], tmp_buf[10], tmp_buf[11]);

        } else {
            param->pwrlim[i].en = 0;
            memset(&param->pwrlim[i], 0, sizeof(param->pwrlim[i]));
        }
    }

    return RFPARAM_SUSS;
}

struct wl_cfg_t *rfparam_cfg_get()
{
#if defined(BL618DG)
    return wl_cfg;
#else
    return g_rfparam_cfg;
#endif
}

uint8_t rfparam_init_mode_get(void)
{
    return g_rfparam_init_mode;
}

void rfparam_init_mode_set(uint8_t mode)
{
    g_rfparam_init_mode = mode;
}

uint32_t rfparam_tlv_base_addr_get()
{
    return g_tlv_base_addr;
}

/****************************************************************************/ /**
 * @brief  rfparam_init
 *
 * @param  base_addr: rftlv base addr
 * 		   rf_para:   param return, can be NULL
 *		   apply_flag:apply any param in rftlv or none
 *
 * @return RFPARAM_SUSS is suss, other is err
 *
*******************************************************************************/
int32_t _rfparam_init(uint32_t base_addr, void *rf_para, uint32_t apply_flag)
{
#if 0
#if defined(WL_API_RMEM_EN) && WL_API_RMEM_EN
    wl_cfg = wl_cfg_get((uint8_t *)WL_API_RMEM_ADDR);
#else
    static uint32_t ram[2048];
    wl_cfg = wl_cfg_get((uint8_t*)ram);
#endif

    wl_cfg->capcode_get = rfparam_get_capcode;
    wl_cfg->capcode_set = rfparam_set_capcode;
    wl_cfg->param_load = NULL; // rfparam_load;
    wl_cfg->en_full_cal = 1;
    wl_cfg->en_param_load = 0;
    wl_cfg->mode = WL_API_MODE_ALL;
    wl_cfg->log_level = 0;
    wl_cfg->log_printf = NULL;
    wl_cfg->param.xtalfreq_hz = 40*1000*1000; //xtal_value;
    wl_cfg->param.country_code = 'C' | ('N' << 8);// country_code CN
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11b)/sizeof(wl_cfg->param.pwrtarget.pwr_11b[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11b[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11g)/sizeof(wl_cfg->param.pwrtarget.pwr_11g[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11g[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11n_ht20)/sizeof(wl_cfg->param.pwrtarget.pwr_11n_ht20[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11n_ht20[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11n_ht40)/sizeof(wl_cfg->param.pwrtarget.pwr_11n_ht40[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11n_ht40[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11ac_vht20)/sizeof(wl_cfg->param.pwrtarget.pwr_11ac_vht20[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11ac_vht20[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11ac_vht40)/sizeof(wl_cfg->param.pwrtarget.pwr_11ac_vht40[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11ac_vht40[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11ac_vht80)/sizeof(wl_cfg->param.pwrtarget.pwr_11ac_vht80[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11ac_vht80[i] = 10;
    }

    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11ax_he20)/sizeof(wl_cfg->param.pwrtarget.pwr_11ax_he20[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11ax_he20[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11ax_he40)/sizeof(wl_cfg->param.pwrtarget.pwr_11ax_he40[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11ax_he40[i] = 10;
    }
    for (int i = 0; i < sizeof(wl_cfg->param.pwrtarget.pwr_11ax_he80)/sizeof(wl_cfg->param.pwrtarget.pwr_11ax_he80[0]); i++)
    {
        wl_cfg->param.pwrtarget.pwr_11ax_he80[i] = 10;
    }

    wl_init();
    return 0;
#endif
    int32_t ret;
    uint32_t xtal_value;
    bflb_ef_ctrl_com_trim_t trim;
#if defined(WL_API_RMEM_EN) && WL_API_RMEM_EN
    g_rfparam_cfg = wl_cfg_get((uint8_t *)WL_API_RMEM_ADDR);
#else
    g_rfparam_cfg = wl_cfg_get();
#endif
    g_rfparam_cfg->capcode_get = rfparam_get_capcode;
    g_rfparam_cfg->capcode_set = rfparam_set_capcode;
    g_rfparam_cfg->param_load = rfparam_load;
    g_rfparam_cfg->en_full_cal = 1;
    g_rfparam_cfg->en_param_load = 1;
    g_rfparam_cfg->mode = WL_API_MODE_ALL;
    g_rfparam_cfg->log_level = WL_LOG_LEVEL_NONE;
    g_rfparam_cfg->log_printf = NULL;

#if defined(BL618DG)
    g_rfparam_cfg->param.ef.stand_alone_ble_lp_only_en = 0;
    g_rfparam_cfg->param.spdt.io_odd = 0xDEADBEEFU;
    g_rfparam_cfg->param.spdt.io_even = 0xDEADBEEFU;
#endif

    HBN_Get_Xtal_Value(&xtal_value);
    g_rfparam_cfg->param.xtalfreq_hz = xtal_value;
    rfparam_printf("xtal value %d\r\n", (int)xtal_value);

#if defined(BL616)
    bflb_ef_ctrl_read_common_trim(NULL, "dcdc_trim", &trim, 1);
    if (trim.empty) {
        rfparam_printf("dcdc_trim empty\r\n");
        rfparam_printf("dcdc_trim use default value 0x80\r\n"); // request from xueliang
        g_rfparam_cfg->param.ef.dcdc_vout_trim_aon = 0x80;
    } else {
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.ef.dcdc_vout_trim_aon = trim.value;
            rfparam_printf("dcdc_trim value %d\r\n", (int)trim.value);
        } else {
            rfparam_printf("dcdc_trim param error\r\n");
            rfparam_printf("dcdc_trim use default value 0x80\r\n"); // request from xueliang
            g_rfparam_cfg->param.ef.dcdc_vout_trim_aon = 0x80;
        }
    }
#else
    // Not Needed in BL616CL and BL618DG
#endif

#if defined(BL616CL) || defined(BL602P)
    bflb_ef_ctrl_read_common_trim(NULL, "rcal", &trim, 1);
    if (trim.empty) {
        rfparam_printf("rcal empty\r\n");
        rfparam_printf("icx use default value 0x80\r\n");
        g_rfparam_cfg->param.ef.icx_code = 0x80;
        rfparam_printf("iptat use default value 0x80\r\n");
        g_rfparam_cfg->param.ef.iptat_code = 0x80;
    } else {
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.ef.icx_code = (0x3f & (trim.value >> 5)); // high 6 bits
            rfparam_printf("icx value %d\r\n", (int)(0x3f & (trim.value >> 5)));
            g_rfparam_cfg->param.ef.iptat_code = (0x1f & trim.value); // low 5 bits
            rfparam_printf("iptat value %d\r\n", (int)(0x1f & trim.value));
        } else {
            rfparam_printf("rcal param error\r\n");
            rfparam_printf("icx use default value 0x80\r\n");
            g_rfparam_cfg->param.ef.icx_code = 0x80;
            rfparam_printf("iptat use default value 0x80\r\n");
            g_rfparam_cfg->param.ef.iptat_code = 0x80;
        }
    }
#elif defined(BL618DG)
    bflb_ef_ctrl_read_common_trim(NULL, "rcal_icx", &trim, 1);
    if (trim.empty) {
        rfparam_printf("rcal_icx empty\r\n");
        rfparam_printf("icx use default value 0x80\r\n");
        g_rfparam_cfg->param.ef.icx_code = 0x80;
    } else {
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.ef.icx_code = trim.value;
            rfparam_printf("icx value %d\r\n", (int)trim.value);
        } else {
            rfparam_printf("rcal_icx param error\r\n");
            rfparam_printf("icx use default value 0x80\r\n");
            g_rfparam_cfg->param.ef.icx_code = 0x80;
        }
    }

    bflb_ef_ctrl_read_common_trim(NULL, "rcal_iptat", &trim, 1);
    if (trim.empty) {
        rfparam_printf("rcal_iptat empty\r\n");
        rfparam_printf("iptat use default value 0x80\r\n");
        g_rfparam_cfg->param.ef.iptat_code = 0x80;
    } else {
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.ef.iptat_code = trim.value;
            rfparam_printf("iptat value %d\r\n", (int)trim.value);
        } else {
            rfparam_printf("rcal_iptat param error\r\n");
            rfparam_printf("iptat use default value 0x80\r\n");
            g_rfparam_cfg->param.ef.iptat_code = 0x80;
        }
    }
#else
    bflb_ef_ctrl_read_common_trim(NULL, "icx", &trim, 1);
    if (trim.empty) {
        rfparam_printf("icx empty\r\n");
        rfparam_printf("icx use default value 0x80\r\n"); // request from xueliang
        g_rfparam_cfg->param.ef.icx_code = 0x80;
    } else {
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.ef.icx_code = trim.value;
            rfparam_printf("icx value %d\r\n", (int)trim.value);
        } else {
            rfparam_printf("icx param error\r\n");
            rfparam_printf("icx use default value 0x80\r\n"); // request from xueliang
            g_rfparam_cfg->param.ef.icx_code = 0x80;
        }
    }

    bflb_ef_ctrl_read_common_trim(NULL, "iptat", &trim, 1);
    if (trim.empty) {
        rfparam_printf("iptat empty\r\n");
        rfparam_printf("iptat use default value 0x80\r\n"); // request from xueliang
        g_rfparam_cfg->param.ef.iptat_code = 0x80;
    } else {
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.ef.iptat_code = trim.value;
            rfparam_printf("iptat value %d\r\n", (int)trim.value);
        } else {
            rfparam_printf("iptat param error\r\n");
            rfparam_printf("iptat use default value 0x80\r\n"); // request from xueliang
            g_rfparam_cfg->param.ef.iptat_code = 0x80;
        }
    }
#endif

#if defined(BL616CL) || defined(BL602P)
    {
        if (rfparam_chip_get_rf_param_media() == RFPARAM_MEDIA_FLASH_OTP) {
            int8_t temperature_mp;

            if (rfparam_chip_flash_otp_read_temperature_mp(&temperature_mp, 1) == 0) {
                g_rfparam_cfg->param.ef.Temperature_MP = temperature_mp;
                rfparam_printf("flash otp temperature_mp value %d\r\n", (int)temperature_mp);
            } else {
                g_rfparam_cfg->param.ef.Temperature_MP = 35;
                rfparam_printf("flash otp temperature_mp unavailable, use default value 35\r\n");
            }
        } else {
            static char *temp_mp_names[] = { "temp_mp5", "temp_mp4", "temp_mp3", "temp_mp2", "temp_mp1", "temp_mp0" };
            bool found = false;
            for (int i = 0; i < sizeof(temp_mp_names) / sizeof(temp_mp_names[0]); i++) {
                bflb_ef_ctrl_read_common_trim(NULL, temp_mp_names[i], &trim, 1);
                if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
                    g_rfparam_cfg->param.ef.Temperature_MP = trim.value;
                    rfparam_printf("%s value %d\r\n", temp_mp_names[i], (int)trim.value);
                    found = true;
                    break;
                }
            }
            if (!found) {
                g_rfparam_cfg->param.ef.Temperature_MP = 35;
                rfparam_printf("temp_mp use default value 35\r\n");
            }
        }
    }

#elif defined(BL618DG)
    g_rfparam_cfg->param.ef.Temperature_MP = 35;
    printf("temp_mp use default value 35\r\n");

#else
    bflb_ef_ctrl_read_common_trim(NULL, "tmp_mp2", &trim, 1);
    if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
        g_rfparam_cfg->param.pwrcal.Temperature_MP = trim.value;
        rfparam_printf("tmp_mp2 value %d\r\n", (int)trim.value);
    } else {
        bflb_ef_ctrl_read_common_trim(NULL, "tmp_mp1", &trim, 1);
        if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
            g_rfparam_cfg->param.pwrcal.Temperature_MP = trim.value;
            rfparam_printf("tmp_mp1 value %d\r\n", (int)trim.value);
        } else {
            bflb_ef_ctrl_read_common_trim(NULL, "tmp_mp0", &trim, 1);
            if (trim.en == 1 && trim.parity == bflb_ef_ctrl_get_trim_parity(trim.value, trim.len)) {
                g_rfparam_cfg->param.pwrcal.Temperature_MP = trim.value;
                rfparam_printf("tmp_mp0 value %d\r\n", (int)trim.value);
            } else {
                g_rfparam_cfg->param.pwrcal.Temperature_MP = 35; // request from xueliang
                rfparam_printf("tmp_mp use default value 35\r\n");
            }
        }
    }
#endif

    ret = wl_init();
    g_rfparam_initialized = (ret == WL_API_STATUS_OK);
    if (ret == WL_API_STATUS_OK) {
        rfparam_init_mode_set(g_rfparam_cfg->mode);
    }

    return ret;
}

/* Retained as an empty compatibility entry point. */
#if IS_ENABLED(CONFIG_COMPAT_V2)
int32_t rfparam_init(uint32_t base_addr, void *rf_para, uint32_t apply_flag)
{
#ifdef CONFIG_SYSINIT
    (void)base_addr;
    (void)rf_para;
    (void)apply_flag;
    printf("[W] deprecated: %s() is handled by SYSINIT, will be removed in Bouffalo SDK v3\r\n", __func__);
    return RFPARAM_SUSS;
#else
    return _rfparam_init(base_addr, rf_para, apply_flag);
#endif
}

#endif /* IS_ENABLED(CONFIG_COMPAT_V2) */
/*
 * FHOST and WL80211 share the RF cold start. WiFi4 and the dedicated WLAN
 * firmware initialize RF in their own startup paths.
 */
#if !defined(CONFIG_WIFI4) && !defined(CONFIG_WLAN) && !defined(CFG_DBG_RUN_ON_FPGA)
static void rfparam_sysinit(const void *arg)
{
    (void)arg;
    /* Only skip cold start after successful board RF setup. */
    if (g_rfparam_initialized) {
        return;
    }
    if (_rfparam_init(0, NULL, 0) != 0) {
        LOG_E("PHY RF init failed!\r\n");
        abort();
    }
}
SYSINIT(rfparam, SI_SUB_WIRELESS, SI_ORDER_FIRST, rfparam_sysinit, NULL);
#endif

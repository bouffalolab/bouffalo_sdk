#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include <lfs.h>
#include <lfs_port.h>

#include <openthread_port.h>
#include <openthread/platform/settings.h>

#ifndef OPENTHREAD_LFS_NAMESPACE
#define OPENTHREAD_LFS_NAMESPACE "/_ot_"
#endif

#ifndef OPENTHREAD_LFS_WIPE_FLAG
#define OPENTHREAD_LFS_WIPE_FLAG "/_ot_wipe_"
#endif

#define OT_MAX_KEY_LEN              (12 + sizeof(OPENTHREAD_LFS_NAMESPACE) + 1)

#ifdef CONFIG_BL_SDK
    static struct lfs_context lfs_ctx = { .partition_name = "PSM" };
    struct lfs_config lfs_cfg = { .read_size = 256,
                                  .prog_size = 256,
                                  .lookahead_size = 256,
                                  .cache_size = 512,
                                  .block_size = 4096,
                                  .block_cycles = 500
                                };
    static lfs_t *lfs = NULL;
#else
    static lfs_t *lfs = NULL;
#endif


void otPlatSettingsInit(otInstance *aInstance, const uint16_t *aSensitiveKeys, uint16_t aSensitiveKeysLength) 
{
    int ret;
    struct lfs_info stat;

    if (NULL == lfs) {
#ifdef CONFIG_BL_SDK
        lfs = lfs_xip_init(&lfs_ctx, &lfs_cfg);
#else
        lfs = lfs_xip_init();
#endif
    }

    OT_UNUSED_VARIABLE(aInstance);
    OT_UNUSED_VARIABLE(aSensitiveKeys);
    OT_UNUSED_VARIABLE(aSensitiveKeysLength);

    /* init namespace */
    ret = lfs_stat(lfs, OPENTHREAD_LFS_NAMESPACE, &stat);
    if (ret == LFS_ERR_OK) {
        assert(stat.type == LFS_TYPE_DIR);

        if (LFS_ERR_OK == lfs_stat(lfs, OPENTHREAD_LFS_WIPE_FLAG, &stat)) {
            otPlatSettingsWipe(aInstance);
        }
        return;
    }

    ret = lfs_mkdir(lfs, OPENTHREAD_LFS_NAMESPACE);
    assert(ret == LFS_ERR_OK);
}

/* A key may hold several values (child info, on-link prefixes). The first one is stored in
 * "ot-<key>", the others in "ot-<key>-<slot>"; the index OpenThread passes counts the slots in use. */
#define OT_SETTINGS_MAX_SLOTS       64

static void settingsPath(char *aPath, otInstance *aInstance, uint16_t aKey, int aSlot)
{
    int len = snprintf(aPath, OT_MAX_KEY_LEN, aInstance ? "%s/ot-%04x" : "%s/_nl%04x", OPENTHREAD_LFS_NAMESPACE, aKey);

    if (aSlot > 0) {
        snprintf(aPath + len, OT_MAX_KEY_LEN - len, "-%d", aSlot);
    }
}

/* Bitmap of the slots in use for a key. Call with the file system lock held. */
static uint64_t settingsSlots(otInstance *aInstance, uint16_t aKey)
{
    static struct lfs_info info; /* too large for the stack of the callers */
    char            name[OT_MAX_KEY_LEN];
    lfs_dir_t       dir = {};
    uint64_t        slots = 0;
    size_t          len;

    len = snprintf(name, sizeof(name), aInstance ? "ot-%04x" : "_nl%04x", aKey);

    if (lfs_dir_open(lfs, &dir, OPENTHREAD_LFS_NAMESPACE) < LFS_ERR_OK) {
        return 0;
    }

    while (lfs_dir_read(lfs, &dir, &info) > LFS_ERR_OK) {
        char          *end;
        unsigned long  slot;

        if (info.type != LFS_TYPE_REG || strncmp(info.name, name, len) != 0) {
            continue;
        }

        if (info.name[len] == '\0') {
            slots |= 1;
        }
        else if (info.name[len] == '-') {
            slot = strtoul(info.name + len + 1, &end, 10);
            if (end != info.name + len + 1 && *end == '\0' && slot > 0 && slot < OT_SETTINGS_MAX_SLOTS) {
                slots |= (uint64_t)1 << slot;
            }
        }
    }

    lfs_dir_close(lfs, &dir);

    return slots;
}

/* Slot of the value at aIndex, -1 when there is none. */
static int settingsSlotAt(uint64_t aSlots, int aIndex)
{
    for (int slot = 0; aIndex >= 0 && slot < OT_SETTINGS_MAX_SLOTS; slot++) {
        if (((aSlots >> slot) & 1) && aIndex-- == 0) {
            return slot;
        }
    }

    return -1;
}

static int settingsWrite(const char *aPath, const uint8_t *aValue, uint16_t aValueLength)
{
    lfs_file_t file;
    int        ret;

    ret = lfs_file_open(lfs, &file, aPath, LFS_O_CREAT | LFS_O_RDWR | LFS_O_TRUNC);
    if (ret != LFS_ERR_OK) {
        return ret;
    }

    if (aValue && aValueLength) {
        ret = lfs_file_write(lfs, &file, aValue, aValueLength);
    }
    lfs_file_close(lfs, &file);

    return ret;
}

static void settingsRemoveSlots(otInstance *aInstance, uint16_t aKey, uint64_t aSlots)
{
    char key[OT_MAX_KEY_LEN];

    for (int slot = 0; slot < OT_SETTINGS_MAX_SLOTS; slot++) {
        if ((aSlots >> slot) & 1) {
            settingsPath(key, aInstance, aKey, slot);
            lfs_remove(lfs, key);
        }
    }
}

otError otPlatSettingsGet(otInstance *aInstance, uint16_t aKey, int aIndex, uint8_t *aValue, uint16_t *aValueLength)
{
    char            key[OT_MAX_KEY_LEN];
    lfs_file_t      file;
    int             ret = LFS_ERR_NOENT;
    int             slot;

    assert(lfs != NULL);

    lfs->cfg->lock(lfs->cfg);

    do {
        slot = settingsSlotAt(settingsSlots(aInstance, aKey), aIndex);
        if (slot < 0) {
            break;
        }

        settingsPath(key, aInstance, aKey, slot);
        ret = lfs_file_open(lfs, &file, key, LFS_O_RDONLY);
        if (ret != LFS_ERR_OK) {
            break;
        }

        if (aValue && aValueLength) {
            ret = lfs_file_read(lfs, &file, aValue, *aValueLength);
            *aValueLength = ret;
        }
        lfs_file_close(lfs, &file);
    } while(0);

    lfs->cfg->unlock(lfs->cfg);

    return ret >= LFS_ERR_OK ? OT_ERROR_NONE: OT_ERROR_NOT_FOUND;
}

otError otPlatSettingsSet(otInstance *aInstance, uint16_t aKey, const uint8_t *aValue, uint16_t aValueLength)
{
    char         key[OT_MAX_KEY_LEN];
    int          ret;

    assert(lfs != NULL);

    lfs->cfg->lock(lfs->cfg);

    settingsPath(key, aInstance, aKey, 0);
    ret = settingsWrite(key, aValue, aValueLength);
    if (ret >= LFS_ERR_OK) {
        settingsRemoveSlots(aInstance, aKey, settingsSlots(aInstance, aKey) & ~(uint64_t)1);
    }

    lfs->cfg->unlock(lfs->cfg);

    return ret >= LFS_ERR_OK ? OT_ERROR_NONE: OT_ERROR_FAILED;
}

otError otPlatSettingsAdd(otInstance *aInstance, uint16_t aKey, const uint8_t *aValue, uint16_t aValueLength)
{
    char         key[OT_MAX_KEY_LEN];
    otError      error = OT_ERROR_NO_BUFS;
    uint64_t     slots;

    assert(lfs != NULL);

    lfs->cfg->lock(lfs->cfg);

    slots = settingsSlots(aInstance, aKey);

    for (int slot = 0; slot < OT_SETTINGS_MAX_SLOTS; slot++) {
        if (!((slots >> slot) & 1)) {
            settingsPath(key, aInstance, aKey, slot);
            error = settingsWrite(key, aValue, aValueLength) >= LFS_ERR_OK ? OT_ERROR_NONE : OT_ERROR_FAILED;
            break;
        }
    }

    lfs->cfg->unlock(lfs->cfg);

    return error;
}

otError otPlatSettingsDelete(otInstance *aInstance, uint16_t aKey, int aIndex)
{
    otError      error = OT_ERROR_NONE;
    uint64_t     slots;
    int          slot;

    assert(lfs != NULL);

    lfs->cfg->lock(lfs->cfg);

    slots = settingsSlots(aInstance, aKey);

    if (aIndex < 0) {
        settingsRemoveSlots(aInstance, aKey, slots);
    }
    else {
        slot = settingsSlotAt(slots, aIndex);
        if (slot >= 0) {
            settingsRemoveSlots(aInstance, aKey, (uint64_t)1 << slot);
        }
        else {
            error = OT_ERROR_NOT_FOUND;
        }
    }

    lfs->cfg->unlock(lfs->cfg);

    return error;
}

void otPlatSettingsWipe(otInstance *aInstance)
{
    char             key[OT_MAX_KEY_LEN];
    lfs_file_t       file;
    int              ret = LFS_ERR_OK;
    lfs_dir_t        dir = {};
    struct lfs_info  info = {};

    OT_UNUSED_VARIABLE(aInstance);

    assert(lfs != NULL);

    lfs->cfg->lock(lfs->cfg);

    do {
        ret = lfs_file_open(lfs, &file, OPENTHREAD_LFS_WIPE_FLAG, LFS_O_CREAT | LFS_O_RDWR);
        if (ret != LFS_ERR_OK) {
            break;
        }
        lfs_file_close(lfs, &file);

        ret = lfs_dir_open(lfs, &dir, OPENTHREAD_LFS_NAMESPACE);
        if (ret < LFS_ERR_OK) {
            break;
        }

        while (1) {
            ret = lfs_dir_read(lfs, &dir, &info);
            if (ret <= LFS_ERR_OK) {
                break;
            }

            if (info.type != LFS_TYPE_REG) {
                continue;
            }

            ret = snprintf(key, OT_MAX_KEY_LEN, "%s/%s", OPENTHREAD_LFS_NAMESPACE, info.name);
            if (ret > OT_MAX_KEY_LEN) {
                continue;
            }

            ret = lfs_remove(lfs, key); 
            if (ret < LFS_ERR_OK) {
                break;
            }
        }

        lfs_dir_close(lfs, &dir);

        lfs_remove(lfs, OPENTHREAD_LFS_WIPE_FLAG);
    } while(0);

    lfs->cfg->unlock(lfs->cfg);
}

void otPlatSettingsDeinit(otInstance *aInstance) {}

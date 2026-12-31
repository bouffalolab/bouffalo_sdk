/*
 * OpenThread settings backend on the SDK lfs_kv store.
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <openthread_port.h>
#include <openthread/platform/settings.h>
#include <lfs_kv.h>

#define OT_SETTINGS_KEY_MAX   32
#define OT_SETTINGS_MAX_SLOTS 64

#ifndef LFS_KV_NAMESPACE
#warning "Set LFS_KV_NAMESPACE=\"/_ot_\" to reuse existing OpenThread settings."
#endif

static void settings_key_slot(char *buf, size_t buf_len, otInstance *aInstance, uint16_t aKey, int aSlot)
{
    int len = snprintf(buf, buf_len, aInstance ? "ot-%04x" : "_nl%04x", aKey);

    if (aSlot > 0) {
        snprintf(buf + len, buf_len - len, "-%d", aSlot);
    }
}

/* the foreach callback: collect the slots in use for one key */
typedef struct {
    otInstance *aInstance;
    uint16_t aKey;
    uint64_t slots;
} settings_slots_ctx_t;

static lfs_kv_err_t settings_slots_cb(const char *key, void *arg)
{
    settings_slots_ctx_t *ctx = arg;
    char name[OT_SETTINGS_KEY_MAX];
    int len = snprintf(name, sizeof(name), ctx->aInstance ? "ot-%04x" : "_nl%04x", ctx->aKey);

    if (strncmp(key, name, len) != 0) {
        return LFS_KV_OK;
    }

    if (key[len] == '\0') {
        ctx->slots |= 1;
    } else if (key[len] == '-') {
        char *end;
        unsigned long slot = strtoul(key + len + 1, &end, 10);

        if (end != key + len + 1 && *end == '\0' && slot > 0 && slot < OT_SETTINGS_MAX_SLOTS) {
            ctx->slots |= (uint64_t)1 << slot;
        }
    }

    return LFS_KV_OK;
}

/* bitmap of the slots in use for a key */
static uint64_t settings_slots(otInstance *aInstance, uint16_t aKey)
{
    settings_slots_ctx_t ctx = {
        .aInstance = aInstance,
        .aKey = aKey,
        .slots = 0,
    };

    lfs_kv_foreach(settings_slots_cb, &ctx);

    return ctx.slots;
}

/* slot of the value at aIndex, -1 when there is none */
static int settings_slot_at(uint64_t aSlots, int aIndex)
{
    for (int slot = 0; aIndex >= 0 && slot < OT_SETTINGS_MAX_SLOTS; slot++) {
        if (((aSlots >> slot) & 1) && aIndex-- == 0) {
            return slot;
        }
    }

    return -1;
}

void otPlatSettingsInit(otInstance *aInstance, const uint16_t *aSensitiveKeys, uint16_t aSensitiveKeysLength)
{
    OT_UNUSED_VARIABLE(aInstance);
    OT_UNUSED_VARIABLE(aSensitiveKeys);
    OT_UNUSED_VARIABLE(aSensitiveKeysLength);
}

otError otPlatSettingsGet(otInstance *aInstance, uint16_t aKey, int aIndex, uint8_t *aValue, uint16_t *aValueLength)
{
    char key[OT_SETTINGS_KEY_MAX];
    int slot;
    size_t saved_len = 0;
    size_t copy;
    otError error = OT_ERROR_NOT_FOUND;
    lfs_t *lfs = lfs_kv_fs();

    lfs->cfg->lock(lfs->cfg);

    do {
        slot = settings_slot_at(settings_slots(aInstance, aKey), aIndex);
        if (slot < 0) {
            break;
        }

        settings_key_slot(key, sizeof(key), aInstance, aKey, slot);
        copy = lfs_kv_get_blob(key, aValue, aValue ? *aValueLength : 0, &saved_len);
        if (saved_len == 0) {
            break;
        }

        if (aValue && aValueLength) {
            *aValueLength = (uint16_t)copy;
        }
        error = OT_ERROR_NONE;
    } while (0);

    lfs->cfg->unlock(lfs->cfg);

    return error;
}

otError otPlatSettingsSet(otInstance *aInstance, uint16_t aKey, const uint8_t *aValue, uint16_t aValueLength)
{
    char key[OT_SETTINGS_KEY_MAX];
    uint64_t slots;
    lfs_kv_err_t err;
    lfs_t *lfs = lfs_kv_fs();

    lfs->cfg->lock(lfs->cfg);

    settings_key_slot(key, sizeof(key), aInstance, aKey, 0);
    err = lfs_kv_set_blob(key, aValue, aValueLength);
    if (err == LFS_KV_OK) {
        /* a Set replaces the whole key: drop every slot above the first */
        slots = settings_slots(aInstance, aKey) & ~(uint64_t)1;
        for (int slot = 1; slot < OT_SETTINGS_MAX_SLOTS; slot++) {
            if ((slots >> slot) & 1) {
                settings_key_slot(key, sizeof(key), aInstance, aKey, slot);
                lfs_kv_del(key);
            }
        }
    }

    lfs->cfg->unlock(lfs->cfg);

    return err == LFS_KV_OK ? OT_ERROR_NONE : OT_ERROR_FAILED;
}

otError otPlatSettingsAdd(otInstance *aInstance, uint16_t aKey, const uint8_t *aValue, uint16_t aValueLength)
{
    char key[OT_SETTINGS_KEY_MAX];
    uint64_t slots;
    lfs_kv_err_t err = LFS_KV_ERR_FULL;
    lfs_t *lfs = lfs_kv_fs();

    lfs->cfg->lock(lfs->cfg);

    slots = settings_slots(aInstance, aKey);

    for (int slot = 0; slot < OT_SETTINGS_MAX_SLOTS; slot++) {
        if (!((slots >> slot) & 1)) {
            settings_key_slot(key, sizeof(key), aInstance, aKey, slot);
            err = lfs_kv_set_blob(key, aValue, aValueLength);
            break;
        }
    }

    lfs->cfg->unlock(lfs->cfg);

    return err == LFS_KV_OK ? OT_ERROR_NONE : OT_ERROR_FAILED;
}

otError otPlatSettingsDelete(otInstance *aInstance, uint16_t aKey, int aIndex)
{
    char key[OT_SETTINGS_KEY_MAX];
    uint64_t slots;
    int slot;
    otError error = OT_ERROR_NONE;
    lfs_t *lfs = lfs_kv_fs();

    lfs->cfg->lock(lfs->cfg);

    slots = settings_slots(aInstance, aKey);

    if (aIndex < 0) {
        /* remove every value of the key */
        for (int s = 0; s < OT_SETTINGS_MAX_SLOTS; s++) {
            if ((slots >> s) & 1) {
                settings_key_slot(key, sizeof(key), aInstance, aKey, s);
                lfs_kv_del(key);
            }
        }
    } else {
        slot = settings_slot_at(slots, aIndex);
        if (slot >= 0) {
            settings_key_slot(key, sizeof(key), aInstance, aKey, slot);
            lfs_kv_del(key);
        } else {
            error = OT_ERROR_NOT_FOUND;
        }
    }

    lfs->cfg->unlock(lfs->cfg);

    return error;
}

static lfs_kv_err_t settings_wipe_cb(const char *key, void *arg)
{
    /* only clear the ot settings keys: other components share the kv store */
    if (strncmp(key, "ot-", 3) == 0 || strncmp(key, "_nl", 3) == 0) {
        lfs_kv_del(key);
    }

    return LFS_KV_OK;
}

void otPlatSettingsWipe(otInstance *aInstance)
{
    lfs_t *lfs = lfs_kv_fs();

    lfs->cfg->lock(lfs->cfg);

    lfs_kv_foreach(settings_wipe_cb, NULL);

    lfs->cfg->unlock(lfs->cfg);
}

void otPlatSettingsDeinit(otInstance *aInstance)
{
    OT_UNUSED_VARIABLE(aInstance);
}

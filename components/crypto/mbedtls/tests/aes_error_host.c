/* Functional return-value/state fixture; the marker is not a cipher answer. */
#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bflb_sec_aes.h"
#include "bflb_sec_mutex.h"
#include "hardware/sec_eng_reg.h"
#include "mbedtls/aes.h"
#include "mbedtls/error.h"
#include "mbedtls/platform.h"

#define REG_BASE   0x1000U
#define SENTINEL   0xa5U
#define DMA_MARKER 0x5aU

static struct bflb_device_s device = { REG_BASE };
static uint32_t registers[0x1000 / 4];
static unsigned update_calls;
static unsigned fail_update;
static unsigned fake_ms;
static unsigned take_calls;
static unsigned give_calls;
static unsigned unowned_submissions;
static unsigned busy_writes;
static int locked;
static int fail_take;
static int fail_give;
static int busy;
static int last_lhal_rc;

int __real_bflb_aes_link_update(struct bflb_device_s *dev, uint32_t link, const uint8_t *input, uint8_t *output,
                                uint32_t length);

int __wrap_bflb_aes_link_update(struct bflb_device_s *dev, uint32_t link, const uint8_t *input, uint8_t *output,
                                uint32_t length)
{
    last_lhal_rc = __real_bflb_aes_link_update(dev, link, input, output, length);
    return last_lhal_rc;
}

struct bflb_device_s *bflb_device_get_by_name(const char *name)
{
    assert(strcmp(name, BFLB_NAME_SEC_AES) == 0);
    return &device;
}

int bflb_sec_aes_mutex_take(void)
{
    ++take_calls;
    if (fail_take) {
        return -1;
    }
    assert(!locked);
    locked = 1;
    return 0;
}

int bflb_sec_aes_mutex_give(void)
{
    ++give_calls;
    if (fail_give) {
        return -1;
    }
    locked = 0;
    return 0;
}

uint64_t bflb_mtimer_get_time_ms(void)
{
    fake_ms += 101;
    return fake_ms;
}

uint32_t getreg32(uintptr_t address)
{
    assert(address >= REG_BASE && address < REG_BASE + sizeof(registers));
    uint32_t value = registers[(address - REG_BASE) / 4];
    if (address == REG_BASE + SEC_ENG_SE_AES_0_CTRL_OFFSET) {
        value = (value & ~SEC_ENG_SE_AES_0_BUSY) | (busy ? SEC_ENG_SE_AES_0_BUSY : 0);
    }
    return value;
}

void putreg32(uint32_t value, uintptr_t address)
{
    assert(address >= REG_BASE && address < REG_BASE + sizeof(registers));
    if (busy) {
        ++busy_writes;
    }
    registers[(address - REG_BASE) / 4] = value;
    if (address == REG_BASE + SEC_ENG_SE_AES_0_CTRL_OFFSET) {
        registers[(address - REG_BASE) / 4] &= ~(SEC_ENG_SE_AES_0_BUSY | SEC_ENG_SE_AES_0_TRIG_1T);
    }
    if (address == REG_BASE + SEC_ENG_SE_AES_0_CTRL_PROT_OFFSET) {
        registers[SEC_ENG_SE_CTRL_PROT_RD_OFFSET / 4] =
            value == 0x04 ? SEC_ENG_SE_AES_ID1_EN_RD : SEC_ENG_SE_AES_ID0_EN_RD;
    }
    if (address == REG_BASE + SEC_ENG_SE_AES_0_CTRL_OFFSET && (value & SEC_ENG_SE_AES_0_TRIG_1T)) {
        ++update_calls;
        if (!locked) {
            ++unowned_submissions;
        }
        uintptr_t address = registers[SEC_ENG_SE_AES_0_LINK_OFFSET / 4];
        assert(address != 0 && address <= UINT32_MAX);
        struct bflb_aes_link_s *link = (void *)address;
        assert(link->aes_srcaddr != 0 && link->aes_dstaddr != 0);
        if (update_calls == fail_update || busy) {
            busy = 1;
        } else {
            memset((void *)(uintptr_t)link->aes_dstaddr, DMA_MARKER, link->aes_msglen * 16U);
        }
    }
}

static int filled(const void *pointer, size_t length, unsigned char value)
{
    const unsigned char *bytes = pointer;
    for (size_t i = 0; i < length; ++i) {
        if (bytes[i] != value) {
            return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    const char *name = argv[1];
    mbedtls_aes_context ctx;
    unsigned char key[16] = { 0 };
    unsigned char input[32], output[32], iv[16] = { 0 }, stream[16] = { 0 };
    size_t offset = 0;
    int rc;
    int decrypting = strstr(name, "decrypt") != NULL;
    int ecb = strncmp(name, "ecb", 3) == 0;
    int cbc = strncmp(name, "cbc", 3) == 0;
    int prefetch = strncmp(name, "prefetch", 8) == 0;
    size_t length = strstr(name, "second") == NULL ? 16 : 32;

    memset(input, 0x11, sizeof(input));
    memset(output, SENTINEL, sizeof(output));
    registers[SEC_ENG_SE_CTRL_PROT_RD_OFFSET / 4] = SEC_ENG_SE_AES_ID0_EN_RD | SEC_ENG_SE_AES_ID1_EN_RD;
    mbedtls_aes_init(&ctx);
    assert((decrypting ? mbedtls_aes_setkey_dec(&ctx, key, 128) : mbedtls_aes_setkey_enc(&ctx, key, 128)) == 0);

    /* A complete prior call places a known old result in static DMA storage. */
    assert(mbedtls_aes_crypt_ecb(&ctx, decrypting ? MBEDTLS_AES_DECRYPT : MBEDTLS_AES_ENCRYPT, input, output) == 0);
    assert(filled(output, 16, DMA_MARKER));
    update_calls = 0;
    take_calls = 0;
    give_calls = 0;
    unowned_submissions = 0;
    busy_writes = 0;
    memset(output, SENTINEL, sizeof(output));
    if (strstr(name, "timeout") != NULL) {
        fail_update = strstr(name, "second") == NULL ? 1 : 2;
    }
    fail_take = strstr(name, "take_failure") != NULL;
    fail_give = strstr(name, "give_failure") != NULL;

    if (prefetch) {
#if defined(CONFIG_MBEDTLS_GCM_HW_PREFETCH)
        extern int gcm_hw_prefetch_encrypt_block(mbedtls_aes_context *, const unsigned char[16], unsigned char[16]);
        rc = gcm_hw_prefetch_encrypt_block(&ctx, input, output);
#else
        abort();
#endif
    } else if (ecb) {
        rc = mbedtls_aes_crypt_ecb(&ctx, decrypting ? MBEDTLS_AES_DECRYPT : MBEDTLS_AES_ENCRYPT, input, output);
    } else if (cbc) {
        rc = mbedtls_aes_crypt_cbc(&ctx, decrypting ? MBEDTLS_AES_DECRYPT : MBEDTLS_AES_ENCRYPT, length, iv, input,
                                   output);
    } else {
        assert(strncmp(name, "ctr", 3) == 0);
        if (strstr(name, "zero") != NULL) {
            length = 0;
        }
        rc = mbedtls_aes_crypt_ctr(&ctx, length, &offset, iv, stream, input, output);
    }

    printf("CASE name=%s rc=%d lhal_rc=%d updates=%u take_calls=%u give_calls=%u unowned_submissions=%u "
           "busy=%d busy_writes=%u output_unchanged=%d output_first_marker=%d output_second_unchanged=%d "
           "iv_zero=%d iv_last=%u offset=%zu stream_unchanged=%d locked=%d\n",
           name, rc, last_lhal_rc, update_calls, take_calls, give_calls, unowned_submissions, busy, busy_writes,
           filled(output, sizeof(output), SENTINEL), filled(output, 16, DMA_MARKER), filled(output + 16, 16, SENTINEL),
           filled(iv, sizeof(iv), 0), iv[15], offset, filled(stream, sizeof(stream), 0), locked);

#if !defined(EXPECT_FIXED)
    if (fail_update != 0) {
        assert(last_lhal_rc == -ETIMEDOUT && busy && locked == fail_give);
        if (ecb) {
            assert(rc == 0 && filled(output, 16, DMA_MARKER));
        } else {
            assert(rc == MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED);
            if (fail_update == 1) {
                assert(filled(output, sizeof(output), SENTINEL) && filled(iv, sizeof(iv), 0) && offset == 0);
            } else {
                assert(filled(output + 16, 16, SENTINEL));
                assert(!filled(iv, sizeof(iv), 0));
            }
        }
    } else if (fail_take) {
        if (prefetch) {
            assert(rc == MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED && update_calls == 0 && give_calls == 0);
        } else {
            assert(rc == 0 && give_calls == 1 && (length == 0 || unowned_submissions != 0));
        }
    } else if (fail_give) {
        assert(rc == 0 && locked);
    } else {
        assert(rc == 0 && !busy && !locked);
    }
#else
    if (fail_update != 0) {
        assert(last_lhal_rc == -ETIMEDOUT && rc == MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED);
        if (fail_update == 1) {
            assert(filled(output, sizeof(output), SENTINEL) && filled(iv, sizeof(iv), 0) && offset == 0);
        } else {
            assert(filled(output + 16, 16, SENTINEL));
        }
    } else if (fail_take && length != 0) {
        assert(rc == MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED && update_calls == 0 && give_calls == 0);
        assert(filled(output, sizeof(output), SENTINEL));
    } else if (fail_give) {
        assert(rc == MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED && give_calls == 1 && locked);
    } else {
        assert(rc == 0 && !busy && !locked);
    }
#endif
    return 0;
}

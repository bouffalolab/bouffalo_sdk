/* Verify port return contracts; the HAL stubs do not compute any digest. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include "mbedtls/error.h"
#include "mbedtls/platform.h"
#include "bflb_sec_mutex.h"

typedef union {
    mbedtls_sha1_context sha1;
    mbedtls_sha256_context sha256;
    mbedtls_sha512_context sha512;
} hash_context;

static struct bflb_device_s device;
static int take_result;
static int give_result;
static int operation_result;
static unsigned int take_calls;
static unsigned int give_calls;
static unsigned int hardware_calls;
static unsigned int operation_calls;
static unsigned int tests;
static int locked;

struct bflb_device_s *bflb_device_get_by_name(const char *name)
{
    (void)name;
    return &device;
}

void mbedtls_platform_zeroize(void *buffer, size_t length)
{
    memset(buffer, 0, length);
}

void bflb_l1c_dcache_clean_range(void *buffer, size_t length)
{
    (void)buffer;
    (void)length;
}

int bflb_sec_sha_mutex_take(void)
{
    take_calls++;
    if (take_result == 0) {
        assert(!locked);
        locked = 1;
    }
    return take_result;
}

int bflb_sec_sha_mutex_give(void)
{
    give_calls++;
    assert(locked);
    if (give_result == 0) {
        locked = 0;
    }
    return give_result;
}

void bflb_sha_link_init(struct bflb_device_s *dev)
{
    assert(dev == &device && locked);
    hardware_calls++;
}

void bflb_sha_link_deinit(struct bflb_device_s *dev)
{
    assert(dev == &device && locked);
    hardware_calls++;
}

void bflb_sha_init(struct bflb_device_s *dev, uint8_t mode)
{
    assert(dev == &device && mode == SHA_MODE_SHA1 && locked);
    hardware_calls++;
}

#define DEFINE_LINK_STUBS(name, context_type, length_type, digest_length, start_arguments, unused_mode) \
    void bflb_##name##_link_start start_arguments                                                       \
    {                                                                                                   \
        (void)ctx;                                                                                      \
        unused_mode;                                                                                    \
        assert(dev == &device && locked);                                                               \
        operation_calls++;                                                                              \
    }                                                                                                   \
    int bflb_##name##_link_update(struct bflb_device_s *dev, context_type *ctx, const uint8_t *input,   \
                                  length_type length)                                                   \
    {                                                                                                   \
        (void)ctx;                                                                                      \
        assert(dev == &device && input != NULL && length != 0 && locked);                               \
        operation_calls++;                                                                              \
        return operation_result;                                                                        \
    }                                                                                                   \
    int bflb_##name##_link_finish(struct bflb_device_s *dev, context_type *ctx, uint8_t *output)        \
    {                                                                                                   \
        (void)ctx;                                                                                      \
        assert(dev == &device && locked);                                                               \
        operation_calls++;                                                                              \
        if (operation_result == 0) {                                                                    \
            memset(output, 0x6c, digest_length);                                                        \
        }                                                                                               \
        return operation_result;                                                                        \
    }

DEFINE_LINK_STUBS(sha1, struct bflb_sha1_link_ctx_s, uint32_t, 20,
                  (struct bflb_device_s * dev, struct bflb_sha1_link_ctx_s *ctx), (void)0)
DEFINE_LINK_STUBS(sha256, struct bflb_sha256_link_ctx_s, uint32_t, 32,
                  (struct bflb_device_s * dev, struct bflb_sha256_link_ctx_s *ctx, int mode), (void)mode)
DEFINE_LINK_STUBS(sha512, struct bflb_sha512_link_ctx_s, uint64_t, 64,
                  (struct bflb_device_s * dev, struct bflb_sha512_link_ctx_s *ctx, int mode), (void)mode)

int bflb_sha1_once_padded(struct bflb_device_s *dev, const uint8_t *input, uint8_t *output, uint32_t blocks)
{
    assert(dev == &device && input != NULL && blocks != 0 && locked);
    operation_calls++;
    if (operation_result == 0) {
        memset(output, 0x6c, 20);
    }
    return operation_result;
}

#ifdef CONFIG_MBEDTLS_V2
#define SHA_CALL(name, suffix) mbedtls_##name##_##suffix##_ret
#else
#define SHA_CALL(name, suffix) mbedtls_##name##_##suffix
#endif
#define COMMA_ZERO , 0

static int call_hash(unsigned int algorithm, unsigned int operation, hash_context *ctx, const unsigned char *input,
                     size_t length, unsigned char *output)
{
#define DISPATCH(name, member, mode_argument)                       \
    if (operation == 0) {                                           \
        return SHA_CALL(name, starts)(&ctx->member mode_argument);  \
    }                                                               \
    if (operation == 1) {                                           \
        return SHA_CALL(name, update)(&ctx->member, input, length); \
    }                                                               \
    return SHA_CALL(name, finish)(&ctx->member, output)

    if (algorithm == 0) {
        DISPATCH(sha1, sha1, );
    }
    if (algorithm == 1) {
        DISPATCH(sha256, sha256, COMMA_ZERO);
    }
    DISPATCH(sha512, sha512, COMMA_ZERO);
#undef DISPATCH
}

static void reset_fixture(hash_context *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->sha1.sha = &device;
    ctx->sha256.sha = &device;
    ctx->sha512.sha = &device;
    take_result = give_result = operation_result = 0;
    take_calls = give_calls = hardware_calls = operation_calls = 0;
    locked = 0;
}

static void check_hashes(void)
{
    static const size_t digest_lengths[] = { 20, 32, 64 };
    unsigned char input[64] = { 0 };
    unsigned char output[64];
    hash_context ctx;
    hash_context initial;

    for (unsigned int algorithm = 0; algorithm < 3; algorithm++) {
        for (unsigned int operation = 0; operation < 3; operation++) {
            /* Success, failed take, failed give, HAL error, and HAL plus give error. */
            unsigned int scenarios = operation == 0 ? 3 : 5;
            for (unsigned int scenario = 0; scenario < scenarios; scenario++) {
                reset_fixture(&ctx);
                initial = ctx;
                memset(output, 0xa5, sizeof(output));
                take_result = scenario == 1 ? -7 : 0;
                give_result = scenario == 2 || scenario == 4 ? -9 : 0;
                operation_result = scenario >= 3 ? -123 : 0;
                int result = call_hash(algorithm, operation, &ctx, input, sizeof(input), output);
                assert(result == (scenario == 0 ? 0 : MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED));
                assert(take_calls == 1);
                assert(give_calls == (scenario == 1 ? 0U : 1U));
                assert(hardware_calls == (scenario == 1 ? 0U : 1U));
                assert(operation_calls == (scenario == 1 ? 0U : 1U));
                if (scenario == 1) {
                    assert(memcmp(&initial, &ctx, sizeof(ctx)) == 0);
                    assert(output[0] == 0xa5);
                }
                if (scenario == 0 && operation == 2) {
                    for (size_t i = 0; i < sizeof(output); i++) {
                        assert(output[i] == (i < digest_lengths[algorithm] ? 0x6c : 0xa5));
                    }
                }
                tests++;
            }
        }
        reset_fixture(&ctx);
        take_result = -7;
        assert(call_hash(algorithm, 1, &ctx, NULL, 0, output) == 0);
        assert(take_calls == 0 && give_calls == 0 && hardware_calls == 0);
        tests++;
    }
}

static void check_once_padded(void)
{
    _Alignas(32) unsigned char input[64] = { 0 };
    unsigned char output[20];
    hash_context ctx;
    for (unsigned int scenario = 0; scenario < 5; scenario++) {
        reset_fixture(&ctx);
        memset(output, 0xa5, sizeof(output));
        take_result = scenario == 1 ? -7 : 0;
        give_result = scenario == 2 || scenario == 4 ? -9 : 0;
        operation_result = scenario >= 3 ? -123 : 0;
        int expected = scenario == 0 ? 0 : scenario >= 3 ? -123 : MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
        assert(mbedtls_sha1_once_padded(input, output, 1) == expected);
        assert(take_calls == 1 && give_calls == (scenario == 1 ? 0U : 1U));
        assert(hardware_calls == (scenario == 1 ? 0U : 2U));
        assert(operation_calls == (scenario == 1 ? 0U : 1U));
        tests++;
    }
    reset_fixture(&ctx);
    take_result = -7;
    assert(mbedtls_sha1_once_padded(input, output, 0) == 0);
    assert(mbedtls_sha1_once_padded(input + 1, output, 1) == MBEDTLS_ERR_SHA1_BAD_INPUT_DATA);
    assert(take_calls == 0 && give_calls == 0 && hardware_calls == 0);
    tests += 2;
}

#ifdef CONFIG_MBEDTLS_V2
static void check_legacy_wrappers(void)
{
    hash_context ctx;
    unsigned char data[64] = { 0 };
    for (unsigned int algorithm = 0; algorithm < 3; algorithm++) {
        for (unsigned int operation = 0; operation < 3; operation++) {
            reset_fixture(&ctx);
            take_result = -7;
#define LEGACY_CALL(name, member, mode_argument)                  \
    if (operation == 0) {                                         \
        mbedtls_##name##_starts(&ctx.member mode_argument);       \
    } else if (operation == 1) {                                  \
        mbedtls_##name##_update(&ctx.member, data, sizeof(data)); \
    } else {                                                      \
        mbedtls_##name##_finish(&ctx.member, data);               \
    }
            if (algorithm == 0) {
                LEGACY_CALL(sha1, sha1, );
            } else if (algorithm == 1) {
                LEGACY_CALL(sha256, sha256, COMMA_ZERO);
            } else {
                LEGACY_CALL(sha512, sha512, COMMA_ZERO);
            }
#undef LEGACY_CALL
            assert(take_calls == 1 && give_calls == 0 && hardware_calls == 0 && operation_calls == 0);
            tests++;
        }
    }
}
#endif

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "finish-error") == 0) {
        hash_context ctx;
        unsigned char output[64];
        unsigned int mismatches = 0;
        for (unsigned int algorithm = 0; algorithm < 3; algorithm++) {
            reset_fixture(&ctx);
            operation_result = -123;
            int result = call_hash(algorithm, 2, &ctx, NULL, 0, output);
            if (result != MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED) {
                printf("SHA finish mismatch algorithm=%u result=%d expected=%d\n", algorithm, result,
                       MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED);
                mismatches++;
            }
        }
        if (mismatches != 0) {
            return 1;
        }
        puts("SHA finish error contracts PASS");
        return 0;
    }
    check_hashes();
    check_once_padded();
#ifdef CONFIG_MBEDTLS_V2
    check_legacy_wrappers();
#endif
    printf("SHA port return contracts PASS cases=%u\n", tests);
    return 0;
}

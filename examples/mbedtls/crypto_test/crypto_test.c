/* SPDX-License-Identifier: Apache-2.0 */
#include "crypto_test.h"
#include "bflb_clock.h"
#include "bflb_flash.h"
#include "bflb_mtimer.h"
#include "bflb_sec_aes.h"
#include "bflb_sec_pka.h"
#include "bflb_sec_sha.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/version.h"
#if CRYPTO_TEST_USE_PSA
#include "psa/crypto.h"
#endif
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define CRYPTO_TEST_ROUNDS         7U
#define CRYPTO_TEST_BATCH_US       2000U
#define CRYPTO_TEST_MAX_ITERATIONS 16384U

uint8_t crypto_test_input[CRYPTO_TEST_BUFFER_SIZE] __attribute__((aligned(32)));
uint8_t crypto_test_output[CRYPTO_TEST_OUTPUT_SIZE] __attribute__((aligned(32)));
uint8_t crypto_test_scratch[CRYPTO_TEST_OUTPUT_SIZE] __attribute__((aligned(32)));

static unsigned checks;
static unsigned failures;
static unsigned skipped;
static unsigned metrics;
static volatile unsigned route_active;
static volatile unsigned aes_calls;
static volatile unsigned pka_calls;
static volatile unsigned sha_calls;
static mbedtls_ctr_drbg_context random_context;
static mbedtls_entropy_context entropy_context;

static const char *const profiles[] = { "v3_sw", "v3_hw", "v2_sw", "v2_hw", "v3_psa_sw", "v3_psa_hw", "v3_gcm_sw" };

int __real_bflb_aes_link_update(struct bflb_device_s *device, uint32_t address, const uint8_t *input, uint8_t *output,
                                uint32_t length);
void __real_bflb_pka_init(struct bflb_device_s *device);
void __real_bflb_sha_link_init(struct bflb_device_s *device);

int __wrap_bflb_aes_link_update(struct bflb_device_s *device, uint32_t address, const uint8_t *input, uint8_t *output,
                                uint32_t length)
{
    if (route_active) {
        aes_calls++;
    }
    return __real_bflb_aes_link_update(device, address, input, output, length);
}

void __wrap_bflb_pka_init(struct bflb_device_s *device)
{
    if (route_active) {
        pka_calls++;
    }
    __real_bflb_pka_init(device);
}

void __wrap_bflb_sha_link_init(struct bflb_device_s *device)
{
    if (route_active) {
        sha_calls++;
    }
    __real_bflb_sha_link_init(device);
}

static void json_string(const char *text)
{
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == '"' || *p == '\\') {
            putchar('\\');
            putchar(*p);
        } else if (*p < 0x20) {
            printf("\\u%04x", (unsigned)*p);
        } else {
            putchar(*p);
        }
    }
    putchar('"');
}

int crypto_test_check(const char *suite, const char *id, int actual, int expected)
{
    int failed = actual != expected;
    checks++;
    failures += failed;
    printf("CRYPTO {\"type\":\"check\",\"suite\":");
    json_string(suite);
    printf(",\"id\":");
    json_string(id);
    printf(",\"status\":\"%s\",\"actual\":%d,\"expected\":%d}\r\n", failed ? "FAIL" : "PASS", actual, expected);
    return failed ? -1 : 0;
}

int crypto_test_equal(const char *suite, const char *id, const void *actual, const void *expected, size_t length)
{
    return crypto_test_check(suite, id, memcmp(actual, expected, length), 0);
}

void crypto_test_skip(const char *suite, const char *id, const char *reason)
{
    checks++;
    skipped++;
    printf("CRYPTO {\"type\":\"check\",\"suite\":");
    json_string(suite);
    printf(",\"id\":");
    json_string(id);
    printf(",\"status\":\"SKIP\",\"reason\":");
    json_string(reason);
    printf("}\r\n");
}

void crypto_test_route_begin(void)
{
    route_active = 0;
    aes_calls = pka_calls = sha_calls = 0;
    route_active = 1;
}

int crypto_test_route_end(const char *suite, unsigned expected_engines)
{
    route_active = 0;
    int failed;
    if (expected_engines == 0) {
        failed = aes_calls != 0 || pka_calls != 0 || sha_calls != 0;
    } else {
        failed = ((expected_engines & CRYPTO_TEST_ROUTE_AES) && aes_calls == 0) ||
                 ((expected_engines & CRYPTO_TEST_ROUTE_PKA) && pka_calls == 0) ||
                 ((expected_engines & CRYPTO_TEST_ROUTE_SHA) && sha_calls == 0);
    }
    failures += failed;
    printf("CRYPTO {\"type\":\"route\",\"suite\":");
    json_string(suite);
    printf(",\"status\":\"%s\",\"expected_engines\":%u,\"aes_calls\":%u,"
           "\"pka_calls\":%u,\"sha_calls\":%u}\r\n",
           failed ? "FAIL" : "PASS", expected_engines, aes_calls, pka_calls, sha_calls);
    return failed ? -1 : 0;
}

int crypto_test_random(void *context, unsigned char *output, size_t length)
{
    (void)context;
    return mbedtls_ctr_drbg_random(&random_context, output, length);
}

#if defined(CONFIG_CRYPTO_TEST_BENCH)
/* Calibration and measured rounds share one call frame, separate from statistics and output. */
static __attribute__((noinline)) int timed_batch(crypto_test_operation_t run, void *context, unsigned iterations,
                                              uint64_t *elapsed)
{
    uint64_t begin = bflb_mtimer_get_time_us();
    for (unsigned i = 0; i < iterations; i++) {
        int ret = run(context);
        if (ret != 0) {
            return ret;
        }
    }
    *elapsed = bflb_mtimer_get_time_us() - begin;
    return 0;
}
#endif

void crypto_test_benchmark(const char *suite, const char *operation, unsigned key_bits, size_t bytes,
                           const char *lifecycle, crypto_test_operation_t run, void *context)
{
#if defined(CONFIG_CRYPTO_TEST_BENCH)
    unsigned saved_route = route_active;
    uint64_t elapsed = 0;
    uint64_t samples[CRYPTO_TEST_ROUNDS];
    unsigned iterations = 1;
    int ret;
    char id[112];
    route_active = 0;
    ret = run(context);
    snprintf(id, sizeof(id), "%s_%u_%lu_%s_return", operation, key_bits, (unsigned long)bytes, lifecycle);
    if (ret != 0) {
        crypto_test_check(suite, id, ret, 0);
        route_active = saved_route;
        return;
    }
    do {
        ret = timed_batch(run, context, iterations, &elapsed);
        if (ret != 0) {
            crypto_test_check(suite, id, ret, 0);
            route_active = saved_route;
            return;
        }
        if (elapsed >= CRYPTO_TEST_BATCH_US || iterations == CRYPTO_TEST_MAX_ITERATIONS) {
            break;
        }
        iterations *= 2;
    } while (1);
    for (unsigned i = 0; i < CRYPTO_TEST_ROUNDS; i++) {
        ret = timed_batch(run, context, iterations, &elapsed);
        if (ret != 0 || elapsed == 0) {
            crypto_test_check(suite, id, ret != 0 ? ret : -1, 0);
            route_active = saved_route;
            return;
        }
        samples[i] = (elapsed * 1000U + iterations / 2U) / iterations;
    }
    for (unsigned i = 1; i < CRYPTO_TEST_ROUNDS; i++) {
        uint64_t value = samples[i];
        unsigned j = i;
        while (j > 0 && samples[j - 1] > value) {
            samples[j] = samples[j - 1];
            j--;
        }
        samples[j] = value;
    }
    metrics++;
    printf("CRYPTO {\"type\":\"metric\",\"suite\":");
    json_string(suite);
    printf(",\"operation\":");
    json_string(operation);
    printf(",\"key_bits\":%u,\"bytes\":%lu,\"lifecycle\":", key_bits, (unsigned long)bytes);
    json_string(lifecycle);
    printf(",\"rounds\":%u,\"iterations\":%u,\"p50_ns\":%" PRIu64 ",\"p95_ns\":%" PRIu64 "}\r\n", CRYPTO_TEST_ROUNDS,
           iterations, samples[CRYPTO_TEST_ROUNDS / 2], samples[CRYPTO_TEST_ROUNDS - 1]);
    route_active = saved_route;
#else
    (void)suite;
    (void)operation;
    (void)key_bits;
    (void)bytes;
    (void)lifecycle;
    (void)run;
    (void)context;
#endif
}

static void metadata(unsigned long cpu_hz, unsigned long bus_hz)
{
    const char *core = "single";
#if defined(CPU_ID)
    if (CPU_ID[0] != '\0') {
        core = CPU_ID;
    }
#endif
    printf("CRYPTO {\"type\":\"meta\",\"schema\":1,\"profile\":");
    json_string(profiles[CONFIG_CRYPTO_TEST_PROFILE]);
    printf(",\"profile_id\":%d,\"api\":\"%s\",\"mbedtls\":", CONFIG_CRYPTO_TEST_PROFILE,
           CRYPTO_TEST_USE_PSA ? "psa" : "mbedtls");
    json_string(MBEDTLS_VERSION_STRING);
    printf(",\"chip\":");
    json_string(CHIP);
    printf(",\"core\":");
    json_string(core);
    printf(",\"board\":");
    json_string(BOARD);
    printf(",\"cpu_hz\":%lu,\"bus_hz\":%lu,\"compiler\":", cpu_hz, bus_hz);
    json_string(CRYPTO_TEST_COMPILER_ID);
    printf(",\"flash_jedec_id\":%" PRIu32 ",\"flash_clock_hz\":%" PRIu32 ",\"image_offset\":%" PRIu32,
           bflb_flash_get_jedec_id(), bflb_clk_get_peripheral_clock(BFLB_DEVICE_TYPE_FLASH, 0),
           bflb_flash_get_image_offset());
    printf(",\"optimization\":");
    json_string(CONFIG_GCC_OPTIMISE_LEVEL);
    printf(",\"code_memory\":");
#if defined(CONFIG_PSRAM_XIP)
    json_string("psram_xip");
#elif defined(CONFIG_PSRAM_COPY_CODE)
    json_string("psram_copy");
#else
    json_string("flash_xip");
#endif
    printf(",\"buffer\":\"static_aligned32\",\"timing\":\"out_of_line_batch_us_v1\",\"bench\":%s}\r\n",
#if defined(CONFIG_CRYPTO_TEST_BENCH)
           "true"
#else
           "false"
#endif
    );
}

void crypto_test_run(void)
{
    unsigned long cpu_hz = bflb_clk_get_system_clock(BFLB_SYSTEM_CPU_CLK);
    unsigned long bus_hz = bflb_clk_get_system_clock(BFLB_SYSTEM_PBCLK);
    const unsigned char personalization[] = "mbedtls-api-ci";
    int ret;
    metadata(cpu_hz, bus_hz);
    crypto_test_check("startup", "library_version", MBEDTLS_VERSION_MAJOR,
                      CONFIG_CRYPTO_TEST_PROFILE == 2 || CONFIG_CRYPTO_TEST_PROFILE == 3 ? 2 : 3);
    mbedtls_entropy_init(&entropy_context);
    mbedtls_ctr_drbg_init(&random_context);
    ret = mbedtls_ctr_drbg_seed(&random_context, mbedtls_entropy_func, &entropy_context, personalization,
                                sizeof(personalization) - 1);
    if (crypto_test_check("startup", "random_seed", ret, 0) != 0) {
        goto cleanup;
    }
#if CRYPTO_TEST_USE_PSA
    ret = psa_crypto_init();
    if (crypto_test_check("startup", "psa_init", ret, PSA_SUCCESS) != 0) {
        goto cleanup;
    }
#endif
    crypto_test_aes();
    crypto_test_aead();
    crypto_test_ec();
    crypto_test_hash();
    crypto_test_check("startup", "cpu_clock_stable", bflb_clk_get_system_clock(BFLB_SYSTEM_CPU_CLK) == cpu_hz, 1);
    crypto_test_check("startup", "bus_clock_stable", bflb_clk_get_system_clock(BFLB_SYSTEM_PBCLK) == bus_hz, 1);

cleanup:
    mbedtls_ctr_drbg_free(&random_context);
    mbedtls_entropy_free(&entropy_context);
    printf("CRYPTO {\"type\":\"summary\",\"status\":\"%s\",\"checks\":%u,\"failed\":%u,"
           "\"skipped\":%u,\"metrics\":%u}\r\n",
           failures == 0 ? "PASS" : "FAIL", checks, failures, skipped, metrics);
}

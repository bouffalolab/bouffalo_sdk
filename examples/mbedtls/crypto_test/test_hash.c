/* SPDX-License-Identifier: Apache-2.0 */
#include "crypto_test.h"

#include <stdio.h>
#include <string.h>

#if CRYPTO_TEST_USE_PSA
#include "psa/crypto.h"
#define HASH_ALG(bits) PSA_ALG_SHA_##bits
typedef psa_algorithm_t hash_algorithm_t;
#else
#include "mbedtls/md.h"
#define HASH_ALG(bits) MBEDTLS_MD_SHA##bits
typedef mbedtls_md_type_t hash_algorithm_t;
#endif

typedef struct {
    const char *name;
    hash_algorithm_t algorithm;
    size_t length;
    unsigned char answer[64];
} hash_case_t;

/* FIPS 180-4 SHA known answers for the three-byte message "abc". */
static const hash_case_t hash_cases[] = {
    { "sha1", HASH_ALG(1), 20, { 0xa9, 0x99, 0x3e, 0x36, 0x47, 0x06, 0x81, 0x6a, 0xba, 0x3e,
                                 0x25, 0x71, 0x78, 0x50, 0xc2, 0x6c, 0x9c, 0xd0, 0xd8, 0x9d } },
    { "sha224",
      HASH_ALG(224),
      28,
      { 0x23, 0x09, 0x7d, 0x22, 0x34, 0x05, 0xd8, 0x22, 0x86, 0x42, 0xa4, 0x77, 0xbd, 0xa2,
        0x55, 0xb3, 0x2a, 0xad, 0xbc, 0xe4, 0xbd, 0xa0, 0xb3, 0xf7, 0xe3, 0x6c, 0x9d, 0xa7 } },
    { "sha256", HASH_ALG(256), 32, { 0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                                     0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                                     0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad } },
    { "sha384", HASH_ALG(384), 48, { 0xcb, 0x00, 0x75, 0x3f, 0x45, 0xa3, 0x5e, 0x8b, 0xb5, 0xa0, 0x3d, 0x69,
                                     0x9a, 0xc6, 0x50, 0x07, 0x27, 0x2c, 0x32, 0xab, 0x0e, 0xde, 0xd1, 0x63,
                                     0x1a, 0x8b, 0x60, 0x5a, 0x43, 0xff, 0x5b, 0xed, 0x80, 0x86, 0x07, 0x2b,
                                     0xa1, 0xe7, 0xcc, 0x23, 0x58, 0xba, 0xec, 0xa1, 0x34, 0xc8, 0x25, 0xa7 } },
    { "sha512", HASH_ALG(512), 64, { 0xdd, 0xaf, 0x35, 0xa1, 0x93, 0x61, 0x7a, 0xba, 0xcc, 0x41, 0x73, 0x49, 0xae,
                                     0x20, 0x41, 0x31, 0x12, 0xe6, 0xfa, 0x4e, 0x89, 0xa9, 0x7e, 0xa2, 0x0a, 0x9e,
                                     0xee, 0xe6, 0x4b, 0x55, 0xd3, 0x9a, 0x21, 0x92, 0x99, 0x2a, 0x27, 0x4f, 0xc1,
                                     0xa8, 0x36, 0xba, 0x3c, 0x23, 0xa3, 0xfe, 0xeb, 0xbd, 0x45, 0x4d, 0x44, 0x23,
                                     0x64, 0x3c, 0xe8, 0x0e, 0x2a, 0x9a, 0xc9, 0x4f, 0xa5, 0x4c, 0xa4, 0x9f } },
};

static int hash_compute(const hash_case_t *test, unsigned char output[64], size_t *length)
{
    static const unsigned char message[] = "abc";
#if CRYPTO_TEST_USE_PSA
    return psa_hash_compute(test->algorithm, message, sizeof(message) - 1, output, 64, length);
#else
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(test->algorithm);
    int ret;

    if (info == NULL) {
        return MBEDTLS_ERR_MD_FEATURE_UNAVAILABLE;
    }
    ret = mbedtls_md(info, message, sizeof(message) - 1, output);
    if (ret == 0) {
        *length = mbedtls_md_get_size(info);
    }
    return ret;
#endif
}

static int hash_stream(const hash_case_t *test, unsigned char output[64], size_t *length)
{
    static const unsigned char message[] = "abc";
    int ret;
#if CRYPTO_TEST_USE_PSA
    psa_hash_operation_t operation = PSA_HASH_OPERATION_INIT;

    ret = psa_hash_setup(&operation, test->algorithm);
    if (ret == 0) {
        ret = psa_hash_update(&operation, message, 1);
    }
    if (ret == 0) {
        ret = psa_hash_update(&operation, NULL, 0);
    }
    if (ret == 0) {
        ret = psa_hash_update(&operation, message + 1, 2);
    }
    if (ret == 0) {
        ret = psa_hash_finish(&operation, output, 64, length);
    }
    int cleanup = psa_hash_abort(&operation);
    return ret != 0 ? ret : cleanup;
#else
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(test->algorithm);
    mbedtls_md_context_t context;

    if (info == NULL) {
        return MBEDTLS_ERR_MD_FEATURE_UNAVAILABLE;
    }
    mbedtls_md_init(&context);
    ret = mbedtls_md_setup(&context, info, 0);
    if (ret == 0) {
        ret = mbedtls_md_starts(&context);
    }
    if (ret == 0) {
        ret = mbedtls_md_update(&context, message, 1);
    }
    if (ret == 0) {
        ret = mbedtls_md_update(&context, NULL, 0);
    }
    if (ret == 0) {
        ret = mbedtls_md_update(&context, message + 1, 2);
    }
    if (ret == 0) {
        ret = mbedtls_md_finish(&context, output);
    }
    if (ret == 0) {
        *length = mbedtls_md_get_size(info);
    }
    mbedtls_md_free(&context);
    return ret;
#endif
}

static void test_hash_case(const hash_case_t *test)
{
    char id[40];
    unsigned char output[64];
    size_t length = 0;
    int ret = hash_compute(test, output, &length);

    snprintf(id, sizeof(id), "compute_%s", test->name);
    crypto_test_check("sha", id, ret, 0);
    snprintf(id, sizeof(id), "kat_%s", test->name);
    if (ret == 0 && length == test->length) {
        crypto_test_equal("sha", id, output, test->answer, test->length);
    } else {
        crypto_test_check("sha", id, ret != 0 ? ret : -1, 0);
    }
    length = 0;
    ret = hash_stream(test, output, &length);
    snprintf(id, sizeof(id), "stream_api_%s", test->name);
    crypto_test_check("sha", id, ret, 0);
    snprintf(id, sizeof(id), "stream_%s", test->name);
    if (ret == 0 && length == test->length) {
        crypto_test_equal("sha", id, output, test->answer, test->length);
    } else {
        crypto_test_check("sha", id, ret != 0 ? ret : -1, 0);
    }
}

static void test_hmac(void)
{
    /* RFC 4231 test case 1, HMAC-SHA-256. */
    static const unsigned char answer[32] = {
        0xb0, 0x34, 0x4c, 0x61, 0xd8, 0xdb, 0x38, 0x53, 0x5c, 0xa8, 0xaf, 0xce, 0xaf, 0x0b, 0xf1, 0x2b,
        0x88, 0x1d, 0xc2, 0x00, 0xc9, 0x83, 0x3d, 0xa7, 0x26, 0xe9, 0x37, 0x6c, 0x2e, 0x32, 0xcf, 0xf7,
    };
    static const unsigned char message[] = "Hi There";
    unsigned char key[20];
    unsigned char output[64];
    size_t length = 32;
    int ret;

    memset(key, 0x0b, sizeof(key));
#if CRYPTO_TEST_USE_PSA
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    mbedtls_svc_key_id_t handle = MBEDTLS_SVC_KEY_ID_INIT;
    psa_set_key_lifetime(&attributes, PSA_KEY_LIFETIME_VOLATILE);
    psa_set_key_type(&attributes, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&attributes, sizeof(key) * 8);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_MESSAGE | PSA_KEY_USAGE_VERIFY_MESSAGE);
    psa_set_key_algorithm(&attributes, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    ret = psa_import_key(&attributes, key, sizeof(key), &handle);
    psa_reset_key_attributes(&attributes);
    crypto_test_check("sha", "hmac_import", ret, 0);
    if (ret == 0) {
        ret = psa_mac_compute(handle, PSA_ALG_HMAC(PSA_ALG_SHA_256), message, sizeof(message) - 1, output,
                              sizeof(output), &length);
    }
#else
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    ret = info == NULL ? MBEDTLS_ERR_MD_FEATURE_UNAVAILABLE :
                         mbedtls_md_hmac(info, key, sizeof(key), message, sizeof(message) - 1, output);
#endif
    crypto_test_check("sha", "hmac_api", ret, 0);
    if (ret == 0 && length == sizeof(answer)) {
        crypto_test_equal("sha", "kat_hmac_sha256", output, answer, sizeof(answer));
    } else {
        crypto_test_check("sha", "kat_hmac_sha256", ret != 0 ? ret : -1, 0);
    }
#if CRYPTO_TEST_USE_PSA
    if (ret == 0) {
        ret =
            psa_mac_verify(handle, PSA_ALG_HMAC(PSA_ALG_SHA_256), message, sizeof(message) - 1, answer, sizeof(answer));
        crypto_test_check("sha", "hmac_verify", ret, 0);
        output[0] ^= 1;
        ret =
            psa_mac_verify(handle, PSA_ALG_HMAC(PSA_ALG_SHA_256), message, sizeof(message) - 1, output, sizeof(answer));
        crypto_test_check("sha", "reject_hmac_sha256", ret, PSA_ERROR_INVALID_SIGNATURE);
    }
    if (!mbedtls_svc_key_id_is_null(handle)) {
        crypto_test_check("sha", "hmac_destroy", psa_destroy_key(handle), 0);
    }
#endif
}

void crypto_test_hash(void)
{
    crypto_test_route_begin();
    for (size_t i = 0; i < sizeof(hash_cases) / sizeof(hash_cases[0]); i++) {
        test_hash_case(&hash_cases[i]);
    }
    test_hmac();
    crypto_test_route_end("sha", CRYPTO_TEST_USE_HW ? CRYPTO_TEST_ROUTE_SHA : 0);
}

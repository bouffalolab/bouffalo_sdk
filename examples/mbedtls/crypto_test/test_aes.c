/* SPDX-License-Identifier: Apache-2.0 */
#include "crypto_test.h"
#include <stdio.h>
#include <string.h>
#include "mbedtls/aes.h"
#if CRYPTO_TEST_USE_PSA
#include "psa/crypto.h"
#endif
#include "aes_vectors.h"

enum aes_mode { TEST_ECB, TEST_CBC, TEST_CTR, TEST_XTS };

typedef struct {
    enum aes_mode mode;
    unsigned bits;
    int encrypt;
    int fresh;
    size_t length;
    const unsigned char *key;
    const unsigned char *iv;
    const unsigned char *input;
    unsigned char *output;
    int opened;
#if CRYPTO_TEST_USE_PSA
    mbedtls_svc_key_id_t key_id;
#else
    mbedtls_aes_context aes;
    mbedtls_aes_xts_context xts;
#endif
} aes_operation_t;

static const char *const aes_suites[] = { "aes_ecb", "aes_cbc", "aes_ctr", "aes_xts" };

#if CRYPTO_TEST_USE_PSA
static psa_algorithm_t aes_algorithm(enum aes_mode mode)
{
    static const psa_algorithm_t algorithms[] = { PSA_ALG_ECB_NO_PADDING, PSA_ALG_CBC_NO_PADDING, PSA_ALG_CTR,
                                                  PSA_ALG_XTS };
    return algorithms[mode];
}
#endif

static int aes_open(aes_operation_t *operation)
{
    int ret;
#if CRYPTO_TEST_USE_PSA
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attributes, operation->bits);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attributes, aes_algorithm(operation->mode));
    ret = psa_import_key(&attributes, operation->key, operation->bits / 8, &operation->key_id);
    psa_reset_key_attributes(&attributes);
    operation->opened = ret == PSA_SUCCESS;
#else
    if (operation->mode == TEST_XTS) {
        mbedtls_aes_xts_init(&operation->xts);
        operation->opened = 1;
        if (operation->encrypt) {
            ret = mbedtls_aes_xts_setkey_enc(&operation->xts, operation->key, operation->bits);
        } else {
            ret = mbedtls_aes_xts_setkey_dec(&operation->xts, operation->key, operation->bits);
        }
    } else {
        mbedtls_aes_init(&operation->aes);
        operation->opened = 1;
        if (operation->encrypt || operation->mode == TEST_CTR) {
            ret = mbedtls_aes_setkey_enc(&operation->aes, operation->key, operation->bits);
        } else {
            ret = mbedtls_aes_setkey_dec(&operation->aes, operation->key, operation->bits);
        }
    }
#endif
    return ret;
}

static int aes_close(aes_operation_t *operation)
{
    int ret = 0;
    if (!operation->opened) {
        return 0;
    }
#if CRYPTO_TEST_USE_PSA
    ret = psa_destroy_key(operation->key_id);
#else
    if (operation->mode == TEST_XTS) {
        mbedtls_aes_xts_free(&operation->xts);
    } else {
        mbedtls_aes_free(&operation->aes);
    }
#endif
    operation->opened = 0;
    return ret;
}

/* Each operation starts a data unit; split is an update boundary inside it. */
static int aes_apply(aes_operation_t *operation, const unsigned char *input, unsigned char *output, size_t length,
                     size_t split)
{
    int ret;
#if CRYPTO_TEST_USE_PSA
    psa_cipher_operation_t cipher = PSA_CIPHER_OPERATION_INIT;
    size_t written = 0;
    size_t total = 0;
    int cleanup;
    if (operation->encrypt) {
        ret = psa_cipher_encrypt_setup(&cipher, operation->key_id, aes_algorithm(operation->mode));
    } else {
        ret = psa_cipher_decrypt_setup(&cipher, operation->key_id, aes_algorithm(operation->mode));
    }
    if (ret == 0 && operation->mode != TEST_ECB) {
        ret = psa_cipher_set_iv(&cipher, operation->iv, 16);
    }
    if (ret == 0 && split != 0) {
        ret = psa_cipher_update(&cipher, input, split, output, length, &written);
        total = written;
    }
    if (ret == 0) {
        ret = psa_cipher_update(&cipher, input + split, length - split, output + total, length - total, &written);
        total += written;
    }
    if (ret == 0) {
        ret = psa_cipher_finish(&cipher, output + total, length - total, &written);
        total += written;
    }
    if (ret == 0 && total != length) {
        ret = PSA_ERROR_GENERIC_ERROR;
    }
    cleanup = psa_cipher_abort(&cipher);
    if (ret == 0) {
        ret = cleanup;
    }
#else
    unsigned char iv[16];
    unsigned char stream[16] = { 0 };
    size_t offset = 0;
    int direction = operation->encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT;
    memcpy(iv, operation->iv, sizeof(iv));
    if (operation->mode == TEST_ECB) {
        ret = mbedtls_aes_crypt_ecb(&operation->aes, direction, input, output);
    } else if (operation->mode == TEST_XTS) {
        ret = mbedtls_aes_crypt_xts(&operation->xts, direction, length, iv, input, output);
    } else if (operation->mode == TEST_CBC) {
        ret = 0;
        if (split != 0) {
            ret = mbedtls_aes_crypt_cbc(&operation->aes, direction, split, iv, input, output);
        }
        if (ret == 0) {
            ret = mbedtls_aes_crypt_cbc(&operation->aes, direction, length - split, iv, input + split, output + split);
        }
    } else {
        ret = 0;
        if (split != 0) {
            ret = mbedtls_aes_crypt_ctr(&operation->aes, split, &offset, iv, stream, input, output);
        }
        if (ret == 0) {
            ret = mbedtls_aes_crypt_ctr(&operation->aes, length - split, &offset, iv, stream, input + split,
                                        output + split);
        }
    }
#endif
    return ret;
}

#if defined(CONFIG_CRYPTO_TEST_BENCH)
static int aes_benchmark_run(void *context)
{
    aes_operation_t *operation = context;
    int ret = 0;
    int cleanup;
    if (operation->fresh) {
        ret = aes_open(operation);
    }
    if (ret == 0) {
        ret = aes_apply(operation, operation->input, operation->output, operation->length, 0);
    }
    if (operation->fresh) {
        cleanup = aes_close(operation);
        if (ret == 0) {
            ret = cleanup;
        }
    }
    return ret;
}
#endif

static int aes_record(const char *suite, const char *prefix, unsigned bits, int actual, int expected)
{
    char id[48];
    snprintf(id, sizeof(id), "%s_%u", prefix, bits);
    return crypto_test_check(suite, id, actual, expected);
}

static int aes_compare(const char *suite, const char *prefix, unsigned bits, const unsigned char *actual,
                       const unsigned char *expected, size_t length)
{
    char id[48];
    snprintf(id, sizeof(id), "%s_%u", prefix, bits);
    return crypto_test_equal(suite, id, actual, expected, length);
}

static void aes_known_answer(enum aes_mode mode, const aes_vector_t *vector)
{
    aes_operation_t operation = { 0 };
    const char *suite = aes_suites[mode];
    unsigned char output[512];
    int failed = 0;
    int ret;
    operation.mode = mode;
    operation.bits = vector->bits;
    operation.key = vector->key;
    operation.iv = vector->iv;
    operation.encrypt = 1;
    ret = aes_open(&operation);
    failed |= aes_record(suite, "setup_encrypt", vector->bits, ret, 0);
    if (ret == 0) {
        ret = aes_apply(&operation, vector->plain, output, vector->length, 0);
        failed |= aes_record(suite, "encrypt", vector->bits, ret, 0);
        if (ret == 0) {
            failed |= aes_compare(suite, "ciphertext", vector->bits, output, vector->cipher, vector->length);
        }
    }
    failed |= aes_record(suite, "close_encrypt", vector->bits, aes_close(&operation), 0);
    operation.encrypt = 0;
    ret = aes_open(&operation);
    failed |= aes_record(suite, "setup_decrypt", vector->bits, ret, 0);
    if (ret == 0) {
        ret = aes_apply(&operation, vector->cipher, output, vector->length, 0);
        failed |= aes_record(suite, "decrypt", vector->bits, ret, 0);
        if (ret == 0) {
            failed |= aes_compare(suite, "plaintext", vector->bits, output, vector->plain, vector->length);
        }
    }
    failed |= aes_record(suite, "close_decrypt", vector->bits, aes_close(&operation), 0);
    aes_record(suite, "kat", vector->bits, failed == 0 ? 0 : -1, 0);
}

static void aes_inplace(enum aes_mode mode, const aes_vector_t *vector)
{
    aes_operation_t operation = { 0 };
    const char *suite = aes_suites[mode];
    unsigned char output[512];
    int ret;
    /* Partial XTS data units are covered separately with disjoint buffers. */
    if (mode == TEST_XTS && vector->length % 16 != 0) {
        vector = &xts_alias_vector;
    }
    operation.mode = mode;
    operation.bits = vector->bits;
    operation.key = vector->key;
    operation.iv = vector->iv;
    for (unsigned direction = 0; direction < 2; ++direction) {
        operation.encrypt = direction == 0;
        ret = aes_open(&operation);
        aes_record(suite, direction == 0 ? "inplace_setup_enc" : "inplace_setup_dec", vector->bits, ret, 0);
        if (ret == 0) {
            memcpy(output, operation.encrypt ? vector->plain : vector->cipher, vector->length);
            ret = aes_apply(&operation, output, output, vector->length, 0);
            aes_record(suite, operation.encrypt ? "inplace_encrypt" : "inplace_decrypt", vector->bits, ret, 0);
            if (ret == 0) {
                aes_compare(suite, operation.encrypt ? "inplace_ciphertext" : "inplace_plaintext", vector->bits, output,
                            operation.encrypt ? vector->cipher : vector->plain, vector->length);
            }
        }
        aes_record(suite, direction == 0 ? "inplace_close_enc" : "inplace_close_dec", vector->bits,
                   aes_close(&operation), 0);
    }
}

static void aes_state_and_lengths(enum aes_mode mode, const aes_vector_t *vector)
{
    aes_operation_t operation = { 0 };
    const char *suite = aes_suites[mode];
    unsigned char input[64];
    unsigned char output[64];
    unsigned char expected[64];
    int reference_ready = 0;
    int ret;
    operation.mode = mode;
    operation.bits = vector->bits;
    operation.key = vector->key;
    operation.iv = vector->iv;
    operation.encrypt = 1;
    ret = aes_open(&operation);
    aes_record(suite, "state_setup", vector->bits, ret, 0);
    if (ret == 0) {
        for (size_t i = 0; i < sizeof(input); ++i) {
            input[i] = vector->plain[i % vector->length];
        }
        if (mode == TEST_CBC || mode == TEST_CTR) {
            ret = aes_apply(&operation, input, expected, sizeof(input), 0);
            aes_record(suite, "whole_update", vector->bits, ret, 0);
            if (ret == 0) {
                reference_ready = 1;
                ret = aes_apply(&operation, input, output, sizeof(input), mode == TEST_CBC ? 16 : 7);
                aes_record(suite, "split_update", vector->bits, ret, 0);
                if (ret == 0) {
                    aes_compare(suite, "state_continuity", vector->bits, output, expected, sizeof(input));
                }
            }
        }
        if (mode == TEST_CBC || mode == TEST_XTS) {
            ret = aes_apply(&operation, input, output, 15, 0);
#if CRYPTO_TEST_USE_PSA
            aes_record(suite, "reject_length", vector->bits, ret, PSA_ERROR_INVALID_ARGUMENT);
#else
            aes_record(suite, "reject_length", vector->bits, ret, MBEDTLS_ERR_AES_INVALID_INPUT_LENGTH);
#endif
        }
        if (mode == TEST_CTR) {
            ret = aes_apply(&operation, input, output, 0, 0);
            aes_record(suite, "zero_length", vector->bits, ret, 0);
        }
    }
    aes_record(suite, "state_close", vector->bits, aes_close(&operation), 0);
    if (reference_ready) {
        operation.encrypt = 0;
        ret = aes_open(&operation);
        aes_record(suite, "state_setup_decrypt", vector->bits, ret, 0);
        if (ret == 0) {
            ret = aes_apply(&operation, expected, output, sizeof(input), mode == TEST_CBC ? 16 : 7);
            aes_record(suite, "split_decrypt", vector->bits, ret, 0);
            if (ret == 0) {
                aes_compare(suite, "decrypt_state_continuity", vector->bits, output, input, sizeof(input));
            }
        }
        aes_record(suite, "state_close_decrypt", vector->bits, aes_close(&operation), 0);
    }
}

static void aes_measure(enum aes_mode mode, const aes_vector_t *vectors, size_t count)
{
#if defined(CONFIG_CRYPTO_TEST_BENCH)
    static const size_t lengths[] = { 16, 1024, 1200, 16384 };
    const char *suite = aes_suites[mode];
    for (size_t v = 0; v < count; ++v) {
        for (size_t b = 0; b < (mode == TEST_ECB ? 1U : 4U); ++b) {
            aes_operation_t operation = { 0 };
            int ret;
            operation.mode = mode;
            operation.bits = vectors[v].bits;
            operation.key = vectors[v].key;
            operation.iv = vectors[v].iv;
            operation.encrypt = 1;
            operation.length = lengths[b];
            operation.input = crypto_test_input;
            operation.output = crypto_test_scratch;
            for (size_t i = 0; i < operation.length; ++i) {
                crypto_test_input[i] = (unsigned char)i;
            }
            ret = aes_open(&operation);
            if (ret == 0) {
                ret = aes_benchmark_run(&operation);
            }
            if (ret == 0) {
                ret = aes_close(&operation);
            } else {
                (void)aes_close(&operation);
            }
            if (ret != 0) {
                char id[48];
                snprintf(id, sizeof(id), "benchmark_setup_%u_%u", operation.bits, (unsigned)operation.length);
                crypto_test_check(suite, id, ret, 0);
                continue;
            }
            for (unsigned direction = 0; direction < 2; ++direction) {
                operation.encrypt = direction == 0;
                operation.input = operation.encrypt ? crypto_test_input : crypto_test_scratch;
                operation.output = crypto_test_output;
                for (unsigned fresh = 0; fresh < 2; ++fresh) {
                    operation.fresh = fresh;
                    ret = fresh ? 0 : aes_open(&operation);
                    if (ret == 0) {
                        crypto_test_benchmark(suite, operation.encrypt ? "encrypt" : "decrypt", operation.bits,
                                              operation.length, fresh ? "fresh" : "reuse", aes_benchmark_run,
                                              &operation);
                    } else {
                        char id[64];
                        snprintf(id, sizeof(id), "benchmark_key_%u_%u_%u", operation.bits, (unsigned)operation.length,
                                 direction);
                        crypto_test_check(suite, id, ret, 0);
                    }
                    ret = aes_close(&operation);
                    if (ret != 0) {
                        char id[64];
                        snprintf(id, sizeof(id), "benchmark_close_%u_%u_%u_%u", operation.bits,
                                 (unsigned)operation.length, direction, fresh);
                        crypto_test_check(suite, id, ret, 0);
                    }
                }
            }
        }
    }
#else
    (void)mode;
    (void)vectors;
    (void)count;
#endif
}

#if CRYPTO_TEST_USE_PSA
static void aes_psa_xts_unavailable(void)
{
    aes_operation_t operation = { 0 };
    psa_cipher_operation_t cipher = PSA_CIPHER_OPERATION_INIT;
    int ret;
    operation.mode = TEST_XTS;
    operation.bits = 256;
    operation.key = xts_vectors[0].key;
    crypto_test_route_begin();
    ret = aes_open(&operation);
    if (ret == 0) {
        ret = psa_cipher_encrypt_setup(&cipher, operation.key_id, PSA_ALG_XTS);
    }
    crypto_test_check("aes_xts", "unsupported_psa_xts", ret, PSA_ERROR_NOT_SUPPORTED);
    crypto_test_check("aes_xts", "unsupported_abort", psa_cipher_abort(&cipher), 0);
    crypto_test_check("aes_xts", "unsupported_close", aes_close(&operation), 0);
    crypto_test_skip("aes_xts", "psa_xts_unavailable", "The built-in PSA cipher backend does not implement XTS");
    crypto_test_route_end("aes_xts", 0);
}
#endif

void crypto_test_aes(void)
{
    static const aes_vector_t *const vectors[] = { ecb_vectors, cbc_vectors, ctr_vectors, xts_vectors };
    static const size_t counts[] = { 3, 3, 3, 2 };
    for (unsigned mode = 0; mode < 4; ++mode) {
#if CRYPTO_TEST_USE_PSA
        if (mode == TEST_XTS) {
            aes_psa_xts_unavailable();
            continue;
        }
#endif
        crypto_test_route_begin();
        for (size_t i = 0; i < counts[mode]; ++i) {
            aes_known_answer((enum aes_mode)mode, &vectors[mode][i]);
            aes_inplace((enum aes_mode)mode, &vectors[mode][i]);
            aes_state_and_lengths((enum aes_mode)mode, &vectors[mode][i]);
        }
        crypto_test_route_end(aes_suites[mode], CRYPTO_TEST_USE_HW ? CRYPTO_TEST_ROUTE_AES : 0);
        aes_measure((enum aes_mode)mode, vectors[mode], counts[mode]);
    }
}

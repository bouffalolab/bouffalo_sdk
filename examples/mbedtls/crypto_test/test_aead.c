/* SPDX-License-Identifier: Apache-2.0 */
#include "crypto_test.h"
#include <stdio.h>
#include <string.h>
#include "mbedtls/gcm.h"
#include "mbedtls/ccm.h"
#include "mbedtls/chachapoly.h"
#if CRYPTO_TEST_USE_PSA
#include "psa/crypto.h"
#endif
#include "aead_vectors.h"

enum aead_mode { TEST_GCM, TEST_CCM, TEST_CHACHAPOLY };

typedef struct {
    enum aead_mode mode;
    unsigned bits;
    int encrypt;
    int fresh;
    int opened;
    size_t length;
    size_t nonce_length;
    size_t aad_length;
    const unsigned char *key;
    const unsigned char *nonce;
    const unsigned char *aad;
    const unsigned char *input;
    unsigned char *output;
#if CRYPTO_TEST_USE_PSA
    mbedtls_svc_key_id_t key_id;
#else
    union {
        mbedtls_gcm_context gcm;
        mbedtls_ccm_context ccm;
        mbedtls_chachapoly_context chachapoly;
    } context;
#endif
} aead_operation_t;

static const char *const aead_suites[] = { "aes_gcm", "aes_ccm", "chachapoly" };

#if CRYPTO_TEST_USE_PSA
static psa_algorithm_t aead_algorithm(enum aead_mode mode)
{
    static const psa_algorithm_t algorithms[] = { PSA_ALG_GCM, PSA_ALG_CCM, PSA_ALG_CHACHA20_POLY1305 };
    return algorithms[mode];
}
#endif

static int aead_open(aead_operation_t *operation)
{
    int ret;
#if CRYPTO_TEST_USE_PSA
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, operation->mode == TEST_CHACHAPOLY ? PSA_KEY_TYPE_CHACHA20 : PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attributes, operation->bits);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attributes, aead_algorithm(operation->mode));
    ret = psa_import_key(&attributes, operation->key, operation->bits / 8, &operation->key_id);
    psa_reset_key_attributes(&attributes);
    operation->opened = ret == PSA_SUCCESS;
#else
    operation->opened = 1;
    if (operation->mode == TEST_GCM) {
        mbedtls_gcm_init(&operation->context.gcm);
        ret = mbedtls_gcm_setkey(&operation->context.gcm, MBEDTLS_CIPHER_ID_AES, operation->key, operation->bits);
    } else if (operation->mode == TEST_CCM) {
        mbedtls_ccm_init(&operation->context.ccm);
        ret = mbedtls_ccm_setkey(&operation->context.ccm, MBEDTLS_CIPHER_ID_AES, operation->key, operation->bits);
    } else {
        mbedtls_chachapoly_init(&operation->context.chachapoly);
        ret = mbedtls_chachapoly_setkey(&operation->context.chachapoly, operation->key);
    }
#endif
    return ret;
}

static int aead_close(aead_operation_t *operation)
{
    int ret = 0;
    if (!operation->opened) {
        return 0;
    }
#if CRYPTO_TEST_USE_PSA
    ret = psa_destroy_key(operation->key_id);
#else
    if (operation->mode == TEST_GCM) {
        mbedtls_gcm_free(&operation->context.gcm);
    } else if (operation->mode == TEST_CCM) {
        mbedtls_ccm_free(&operation->context.ccm);
    } else {
        mbedtls_chachapoly_free(&operation->context.chachapoly);
    }
#endif
    operation->opened = 0;
    return ret;
}

/* The fixture and PSA APIs carry the 16-byte tag after the ciphertext. */
static int aead_apply(aead_operation_t *operation, const unsigned char *input, unsigned char *output, size_t length)
{
    int ret;
#if CRYPTO_TEST_USE_PSA
    size_t written = 0;
    if (operation->encrypt) {
        ret = psa_aead_encrypt(operation->key_id, aead_algorithm(operation->mode), operation->nonce,
                               operation->nonce_length, operation->aad, operation->aad_length, input, length, output,
                               length + 16, &written);
        if (ret == 0 && written != length + 16) {
            ret = PSA_ERROR_GENERIC_ERROR;
        }
    } else {
        ret = psa_aead_decrypt(operation->key_id, aead_algorithm(operation->mode), operation->nonce,
                               operation->nonce_length, operation->aad, operation->aad_length, input, length + 16,
                               output, length, &written);
        if (ret == 0 && written != length) {
            ret = PSA_ERROR_GENERIC_ERROR;
        }
    }
#else
    unsigned char tag[16];
    if (!operation->encrypt) {
        /* Preserve a detached tag when testing the v2 documented overlap. */
        memcpy(tag, input + length, sizeof(tag));
    }
    if (operation->mode == TEST_GCM) {
        if (operation->encrypt) {
            ret = mbedtls_gcm_crypt_and_tag(&operation->context.gcm, MBEDTLS_GCM_ENCRYPT, length, operation->nonce,
                                            operation->nonce_length, operation->aad, operation->aad_length, input,
                                            output, sizeof(tag), tag);
        } else {
            ret = mbedtls_gcm_auth_decrypt(&operation->context.gcm, length, operation->nonce, operation->nonce_length,
                                           operation->aad, operation->aad_length, tag, sizeof(tag), input, output);
        }
    } else if (operation->mode == TEST_CCM) {
        if (operation->encrypt) {
            ret =
                mbedtls_ccm_encrypt_and_tag(&operation->context.ccm, length, operation->nonce, operation->nonce_length,
                                            operation->aad, operation->aad_length, input, output, tag, sizeof(tag));
        } else {
            ret = mbedtls_ccm_auth_decrypt(&operation->context.ccm, length, operation->nonce, operation->nonce_length,
                                           operation->aad, operation->aad_length, input, output, tag, sizeof(tag));
        }
    } else {
        if (operation->encrypt) {
            ret = mbedtls_chachapoly_encrypt_and_tag(&operation->context.chachapoly, length, operation->nonce,
                                                     operation->aad, operation->aad_length, input, output, tag);
        } else {
            ret = mbedtls_chachapoly_auth_decrypt(&operation->context.chachapoly, length, operation->nonce,
                                                  operation->aad, operation->aad_length, tag, input, output);
        }
    }
    if (ret == 0 && operation->encrypt) {
        memcpy(output + length, tag, sizeof(tag));
    }
#endif
    return ret;
}

static int aead_reject_status(enum aead_mode mode)
{
#if CRYPTO_TEST_USE_PSA
    (void)mode;
    return PSA_ERROR_INVALID_SIGNATURE;
#else
    static const int errors[] = { MBEDTLS_ERR_GCM_AUTH_FAILED, MBEDTLS_ERR_CCM_AUTH_FAILED,
                                  MBEDTLS_ERR_CHACHAPOLY_AUTH_FAILED };
    return errors[mode];
#endif
}

static int aead_record(const char *suite, const char *prefix, unsigned bits, int actual, int expected)
{
    char id[48];
    snprintf(id, sizeof(id), "%s_%u", prefix, bits);
    return crypto_test_check(suite, id, actual, expected);
}

static int aead_compare(const char *suite, const char *prefix, unsigned bits, const unsigned char *actual,
                        const unsigned char *expected, size_t length)
{
    char id[48];
    snprintf(id, sizeof(id), "%s_%u", prefix, bits);
    return crypto_test_equal(suite, id, actual, expected, length);
}

static void aead_assign(aead_operation_t *operation, enum aead_mode mode, const aead_vector_t *vector)
{
    memset(operation, 0, sizeof(*operation));
    operation->mode = mode;
    operation->bits = vector->bits;
    operation->key = vector->key;
    operation->nonce = vector->nonce;
    operation->nonce_length = vector->nonce_length;
    operation->aad = vector->aad;
    operation->aad_length = vector->aad_length;
}

static void aead_known_answer(enum aead_mode mode, const aead_vector_t *vector)
{
    aead_operation_t operation;
    const char *suite = aead_suites[mode];
    unsigned char output[528];
    unsigned char combined[528];
    unsigned char *inplace_output = combined;
    const unsigned char *inplace_input = combined;
    int failed = 0;
    int ret;
    aead_assign(&operation, mode, vector);
    operation.encrypt = 1;
    ret = aead_open(&operation);
    failed |= aead_record(suite, "setup", vector->bits, ret, 0);
    if (ret == 0) {
        ret = aead_apply(&operation, vector->plain, output, vector->length);
        failed |= aead_record(suite, "encrypt", vector->bits, ret, 0);
        if (ret == 0) {
            failed |= aead_compare(suite, "ciphertext", vector->bits, output, vector->cipher, vector->length);
            failed |= aead_compare(suite, "tag", vector->bits, output + vector->length, vector->tag, 16);
        }
        memcpy(combined, vector->plain, vector->length);
        ret = aead_apply(&operation, combined, combined, vector->length);
        failed |= aead_record(suite, "inplace_encrypt", vector->bits, ret, 0);
        if (ret == 0) {
            failed |= aead_compare(suite, "inplace_ciphertext", vector->bits, combined, vector->cipher, vector->length);
            failed |= aead_compare(suite, "inplace_tag", vector->bits, combined + vector->length, vector->tag, 16);
        }
        operation.encrypt = 0;
        memcpy(combined, vector->cipher, vector->length);
        memcpy(combined + vector->length, vector->tag, 16);
        ret = aead_apply(&operation, combined, output, vector->length);
        failed |= aead_record(suite, "decrypt", vector->bits, ret, 0);
        if (ret == 0) {
            failed |= aead_compare(suite, "plaintext", vector->bits, output, vector->plain, vector->length);
        }
#if defined(CONFIG_MBEDTLS_V2) && !CRYPTO_TEST_USE_PSA
        if (mode == TEST_GCM) {
            /* The v2 contract requires output behind the overlapping input. */
            memmove(combined + 8, combined, vector->length + 16);
            inplace_input = combined + 8;
        }
#endif
        ret = aead_apply(&operation, inplace_input, inplace_output, vector->length);
        failed |= aead_record(suite, "overlap_decrypt", vector->bits, ret, 0);
        if (ret == 0) {
            failed |=
                aead_compare(suite, "overlap_plaintext", vector->bits, inplace_output, vector->plain, vector->length);
        }
        memcpy(combined, vector->cipher, vector->length);
        memcpy(combined + vector->length, vector->tag, 16);
        combined[vector->length + 15] ^= 1;
        ret = aead_apply(&operation, combined, output, vector->length);
        aead_record(suite, "reject_tag", vector->bits, ret, aead_reject_status(mode));
    }
    failed |= aead_record(suite, "close", vector->bits, aead_close(&operation), 0);
    aead_record(suite, "kat", vector->bits, failed == 0 ? 0 : -1, 0);
}

/* Compare public multipart operations with an independently checked one-shot. */
static int aead_stream(aead_operation_t *operation, const unsigned char *input, unsigned char *output, size_t length)
{
    int ret;
    unsigned char tag[16];
    size_t split = operation->mode == TEST_GCM ? 16 : 7;
#if CRYPTO_TEST_USE_PSA
    psa_aead_operation_t stream = PSA_AEAD_OPERATION_INIT;
    size_t written = 0;
    size_t total = 0;
    size_t tag_length = 0;
    int cleanup;
    if (operation->encrypt) {
        ret = psa_aead_encrypt_setup(&stream, operation->key_id, aead_algorithm(operation->mode));
    } else {
        ret = psa_aead_decrypt_setup(&stream, operation->key_id, aead_algorithm(operation->mode));
    }
    if (ret == 0) {
        ret = psa_aead_set_lengths(&stream, operation->aad_length, length);
    }
    if (ret == 0) {
        ret = psa_aead_set_nonce(&stream, operation->nonce, operation->nonce_length);
    }
    if (ret == 0 && operation->aad_length != 0) {
        ret = psa_aead_update_ad(&stream, operation->aad, operation->aad_length);
    }
    if (ret == 0) {
        ret = psa_aead_update(&stream, input, split, output, length, &written);
        total = written;
    }
    if (ret == 0) {
        ret = psa_aead_update(&stream, input + split, length - split, output + total, length - total, &written);
        total += written;
    }
    if (ret == 0) {
        if (operation->encrypt) {
            ret = psa_aead_finish(&stream, output + total, length - total, &written, tag, sizeof(tag), &tag_length);
        } else {
            ret = psa_aead_verify(&stream, output + total, length - total, &written, input + length, sizeof(tag));
            tag_length = sizeof(tag);
        }
        total += written;
    }
    if (ret == 0 && (total != length || tag_length != 16)) {
        ret = PSA_ERROR_GENERIC_ERROR;
    }
    cleanup = psa_aead_abort(&stream);
    if (ret == 0) {
        ret = cleanup;
    }
#else
    if (operation->mode == TEST_GCM) {
#if defined(CONFIG_MBEDTLS_V2)
        ret =
            mbedtls_gcm_starts(&operation->context.gcm, operation->encrypt ? MBEDTLS_GCM_ENCRYPT : MBEDTLS_GCM_DECRYPT,
                               operation->nonce, operation->nonce_length, operation->aad, operation->aad_length);
        if (ret == 0) {
            ret = mbedtls_gcm_update(&operation->context.gcm, split, input, output);
        }
        if (ret == 0) {
            ret = mbedtls_gcm_update(&operation->context.gcm, length - split, input + split, output + split);
        }
        if (ret == 0) {
            ret = mbedtls_gcm_finish(&operation->context.gcm, tag, sizeof(tag));
        }
#else
        size_t written = 0;
        size_t total = 0;
        ret =
            mbedtls_gcm_starts(&operation->context.gcm, operation->encrypt ? MBEDTLS_GCM_ENCRYPT : MBEDTLS_GCM_DECRYPT,
                               operation->nonce, operation->nonce_length);
        if (ret == 0) {
            ret = mbedtls_gcm_update_ad(&operation->context.gcm, operation->aad, operation->aad_length);
        }
        if (ret == 0) {
            ret = mbedtls_gcm_update(&operation->context.gcm, input, split, output, length, &written);
            total = written;
        }
        if (ret == 0) {
            ret = mbedtls_gcm_update(&operation->context.gcm, input + split, length - split, output + total,
                                     length - total, &written);
            total += written;
        }
        if (ret == 0) {
            ret =
                mbedtls_gcm_finish(&operation->context.gcm, output + total, length - total, &written, tag, sizeof(tag));
            total += written;
        }
        if (ret == 0 && total != length) {
            ret = MBEDTLS_ERR_GCM_BAD_INPUT;
        }
#endif
    } else if (operation->mode == TEST_CCM) {
#if defined(CONFIG_MBEDTLS_V2)
        /* No public CCM multipart API exists in the v2 headers. */
        ret = MBEDTLS_ERR_CCM_BAD_INPUT;
#else
        size_t written = 0;
        size_t total = 0;
        ret =
            mbedtls_ccm_starts(&operation->context.ccm, operation->encrypt ? MBEDTLS_CCM_ENCRYPT : MBEDTLS_CCM_DECRYPT,
                               operation->nonce, operation->nonce_length);
        if (ret == 0) {
            ret = mbedtls_ccm_set_lengths(&operation->context.ccm, operation->aad_length, length, sizeof(tag));
        }
        if (ret == 0) {
            ret = mbedtls_ccm_update_ad(&operation->context.ccm, operation->aad, operation->aad_length);
        }
        if (ret == 0) {
            ret = mbedtls_ccm_update(&operation->context.ccm, input, split, output, length, &written);
            total = written;
        }
        if (ret == 0) {
            ret = mbedtls_ccm_update(&operation->context.ccm, input + split, length - split, output + total,
                                     length - total, &written);
            total += written;
        }
        if (ret == 0) {
            ret = mbedtls_ccm_finish(&operation->context.ccm, tag, sizeof(tag));
        }
        if (ret == 0 && total != length) {
            ret = MBEDTLS_ERR_CCM_BAD_INPUT;
        }
#endif
    } else {
        ret = mbedtls_chachapoly_starts(&operation->context.chachapoly, operation->nonce,
                                        operation->encrypt ? MBEDTLS_CHACHAPOLY_ENCRYPT : MBEDTLS_CHACHAPOLY_DECRYPT);
        if (ret == 0) {
            ret = mbedtls_chachapoly_update_aad(&operation->context.chachapoly, operation->aad, operation->aad_length);
        }
        if (ret == 0) {
            ret = mbedtls_chachapoly_update(&operation->context.chachapoly, split, input, output);
        }
        if (ret == 0) {
            ret = mbedtls_chachapoly_update(&operation->context.chachapoly, length - split, input + split,
                                            output + split);
        }
        if (ret == 0) {
            ret = mbedtls_chachapoly_finish(&operation->context.chachapoly, tag);
        }
    }
#endif
    if (ret == 0 && operation->encrypt) {
        memcpy(output + length, tag, sizeof(tag));
    }
#if !CRYPTO_TEST_USE_PSA
    if (ret == 0 && !operation->encrypt && memcmp(tag, input + length, sizeof(tag)) != 0) {
        ret = aead_reject_status(operation->mode);
    }
#endif
    return ret;
}

static void aead_state_and_lengths(enum aead_mode mode, const aead_vector_t *vector)
{
    aead_operation_t operation;
    const char *suite = aead_suites[mode];
    unsigned char input[128];
    unsigned char expected[144];
    unsigned char output[144];
    size_t length = mode == TEST_GCM ? 32 : vector->length;
    int ret;
    aead_assign(&operation, mode, vector);
    operation.encrypt = 1;
    ret = aead_open(&operation);
    aead_record(suite, "state_setup", vector->bits, ret, 0);
    if (ret == 0) {
        for (size_t i = 0; i < length; ++i) {
            input[i] = vector->plain[i % vector->length];
        }
        if (!(mode == TEST_CCM && CONFIG_CRYPTO_TEST_PROFILE == 2) &&
            !(mode == TEST_CCM && CONFIG_CRYPTO_TEST_PROFILE == 3)) {
            ret = aead_apply(&operation, input, expected, length);
            aead_record(suite, "stream_reference", vector->bits, ret, 0);
            if (ret == 0) {
                ret = aead_stream(&operation, input, output, length);
                aead_record(suite, "stream_update", vector->bits, ret, 0);
                if (ret == 0) {
                    aead_compare(suite, "stream_cipher_and_tag", vector->bits, output, expected, length + 16);
                }
                operation.encrypt = 0;
                ret = aead_stream(&operation, expected, output, length);
                aead_record(suite, "stream_decrypt", vector->bits, ret, 0);
                if (ret == 0) {
                    aead_compare(suite, "stream_plaintext", vector->bits, output, input, length);
                }
                operation.encrypt = 1;
            }
        }
#if CRYPTO_TEST_USE_PSA
        operation.nonce_length = mode == TEST_CCM ? 6 : (mode == TEST_GCM ? 0 : 11);
        ret = aead_apply(&operation, input, output, length);
        aead_record(suite, "reject_nonce_length", vector->bits, ret, PSA_ERROR_INVALID_ARGUMENT);
#else
        if (mode != TEST_CHACHAPOLY) {
            operation.nonce_length = mode == TEST_CCM ? 6 : 0;
            ret = aead_apply(&operation, input, output, length);
            aead_record(suite, "reject_nonce_length", vector->bits, ret,
                        mode == TEST_CCM ? MBEDTLS_ERR_CCM_BAD_INPUT : MBEDTLS_ERR_GCM_BAD_INPUT);
        }
#endif
    }
    aead_record(suite, "state_close", vector->bits, aead_close(&operation), 0);
}

#if defined(CONFIG_CRYPTO_TEST_BENCH)
static int aead_benchmark_run(void *context)
{
    aead_operation_t *operation = context;
    int ret = 0;
    int cleanup;
    if (operation->fresh) {
        ret = aead_open(operation);
    }
    if (ret == 0) {
        ret = aead_apply(operation, operation->input, operation->output, operation->length);
    }
    if (operation->fresh) {
        cleanup = aead_close(operation);
        if (ret == 0) {
            ret = cleanup;
        }
    }
    return ret;
}
#endif

static void aead_measure(enum aead_mode mode, const aead_vector_t *vectors, size_t count)
{
#if defined(CONFIG_CRYPTO_TEST_BENCH)
    static const size_t lengths[] = { 16, 1024, 1200, 16384 };
    const char *suite = aead_suites[mode];
    for (size_t v = 0; v < count; ++v) {
        for (size_t b = 0; b < 4; ++b) {
            aead_operation_t operation;
            int ret;
            aead_assign(&operation, mode, &vectors[v]);
            operation.encrypt = 1;
            operation.length = lengths[b];
            operation.input = crypto_test_input;
            operation.output = crypto_test_scratch;
            for (size_t i = 0; i < operation.length; ++i) {
                crypto_test_input[i] = (unsigned char)i;
            }
            ret = aead_open(&operation);
            if (ret == 0) {
                ret = aead_benchmark_run(&operation);
            }
            if (ret == 0) {
                ret = aead_close(&operation);
            } else {
                (void)aead_close(&operation);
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
                    ret = fresh ? 0 : aead_open(&operation);
                    if (ret == 0) {
                        crypto_test_benchmark(suite, operation.encrypt ? "encrypt" : "decrypt", operation.bits,
                                              operation.length, fresh ? "fresh" : "reuse", aead_benchmark_run,
                                              &operation);
                    } else {
                        char id[64];
                        snprintf(id, sizeof(id), "benchmark_key_%u_%u_%u", operation.bits, (unsigned)operation.length,
                                 direction);
                        crypto_test_check(suite, id, ret, 0);
                    }
                    ret = aead_close(&operation);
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

void crypto_test_aead(void)
{
    static const aead_vector_t *const vectors[] = { gcm_vectors, ccm_vectors, chachapoly_vectors };
    static const size_t counts[] = { 3, 3, 1 };
    for (unsigned mode = 0; mode < 3; ++mode) {
        crypto_test_route_begin();
        for (size_t i = 0; i < counts[mode]; ++i) {
            aead_known_answer((enum aead_mode)mode, &vectors[mode][i]);
            aead_state_and_lengths((enum aead_mode)mode, &vectors[mode][i]);
        }
        crypto_test_route_end(aead_suites[mode], CRYPTO_TEST_USE_HW && mode != TEST_CHACHAPOLY &&
                                                         !(mode == TEST_GCM && CRYPTO_TEST_GCM_SW) ?
                                                     CRYPTO_TEST_ROUTE_AES :
                                                     0);
        aead_measure((enum aead_mode)mode, vectors[mode], counts[mode]);
    }
}

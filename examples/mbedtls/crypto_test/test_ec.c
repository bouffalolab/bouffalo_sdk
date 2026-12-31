/* SPDX-License-Identifier: Apache-2.0 */
#include "crypto_test.h"
#include "ec_vectors.h"

#include <stdio.h>
#include <string.h>

#if CRYPTO_TEST_USE_PSA
#include "psa/crypto.h"
#else
#include "mbedtls/ecdh.h"
#include "mbedtls/ecdsa.h"
#endif

static int ec_status(const char *suite, const char *step, unsigned bits, int actual, int expected)
{
    char id[48];

    snprintf(id, sizeof(id), "%s_p%u", step, bits);
    return crypto_test_check(suite, id, actual, expected);
}

static int ec_equal(const char *suite, const char *step, unsigned bits, const void *actual, const void *expected,
                    size_t length)
{
    char id[48];

    snprintf(id, sizeof(id), "%s_p%u", step, bits);
    return crypto_test_equal(suite, id, actual, expected, length);
}

#if CRYPTO_TEST_USE_PSA
typedef struct {
    const crypto_ec_vector_t *vector;
    mbedtls_svc_key_id_t key;
    psa_algorithm_t algorithm;
    psa_key_usage_t usage;
    unsigned char output[96];
    size_t output_length;
} ec_context_t;

static void ec_attributes(psa_key_attributes_t *attributes, const ec_context_t *context)
{
    psa_set_key_lifetime(attributes, PSA_KEY_LIFETIME_VOLATILE);
    psa_set_key_type(attributes, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(attributes, context->vector->bits);
    psa_set_key_usage_flags(attributes, context->usage);
    psa_set_key_algorithm(attributes, context->algorithm);
}

static int ec_keygen(void *argument)
{
    ec_context_t *context = argument;
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    mbedtls_svc_key_id_t key = MBEDTLS_SVC_KEY_ID_INIT;
    int ret;

    ec_attributes(&attributes, context);
    ret = psa_generate_key(&attributes, &key);
    psa_reset_key_attributes(&attributes);
    if (!mbedtls_svc_key_id_is_null(key)) {
        int cleanup = psa_destroy_key(key);
        if (ret == 0) {
            ret = cleanup;
        }
    }
    return ret;
}

static int ec_derive(void *argument)
{
    ec_context_t *context = argument;
    size_t bytes = context->vector->bits / 8;
    int ret = psa_raw_key_agreement(PSA_ALG_ECDH, context->key, context->vector->ecdh_peer, 1 + 2 * bytes,
                                    context->output, sizeof(context->output), &context->output_length);

    return ret != 0 ? ret : context->output_length == bytes ? 0 : PSA_ERROR_GENERIC_ERROR;
}

static int ec_sign(void *argument)
{
    ec_context_t *context = argument;
    size_t bytes = context->vector->bits / 8;
    int ret = psa_sign_hash(context->key, context->algorithm, context->vector->ecdsa_hash, bytes, context->output,
                            sizeof(context->output), &context->output_length);

    return ret != 0 ? ret : context->output_length == 2 * bytes ? 0 : PSA_ERROR_GENERIC_ERROR;
}

static int ec_verify(void *argument)
{
    ec_context_t *context = argument;

    return psa_verify_hash(context->key, context->algorithm, context->vector->ecdsa_hash, context->vector->bits / 8,
                           context->output, context->output_length);
}

static void test_ecdh(const crypto_ec_vector_t *vector)
{
    ec_context_t context = {
        .vector = vector, .key = MBEDTLS_SVC_KEY_ID_INIT, .algorithm = PSA_ALG_ECDH, .usage = PSA_KEY_USAGE_DERIVE
    };
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    unsigned char public_key[97];
    size_t public_length = 0;
    size_t bytes = vector->bits / 8;
    int primary = 0;
    int ret;

    ec_attributes(&attributes, &context);
    ret = psa_import_key(&attributes, vector->ecdh_private, bytes, &context.key);
    psa_reset_key_attributes(&attributes);
    if (ec_status("ecdh", "import", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = psa_export_public_key(context.key, public_key, sizeof(public_key), &public_length);
    if (ec_status("ecdh", "export", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    if (public_length != 1 + 2 * bytes) {
        ret = -1;
        ec_status("ecdh", "public_length", vector->bits, (int)public_length, (int)(1 + 2 * bytes));
        goto cleanup;
    }
    ret = ec_equal("ecdh", "public", vector->bits, public_key, vector->ecdh_public, public_length);
    if (ret != 0) {
        goto cleanup;
    }
    ret = ec_derive(&context);
    if (ec_status("ecdh", "derive_api", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    primary = 1;
    if (ec_equal("ecdh", "kat", vector->bits, context.output, vector->ecdh_shared, bytes) != 0) {
        goto cleanup;
    }
    crypto_test_benchmark("ecdh", "keygen", vector->bits, 0, "fresh", ec_keygen, &context);
    crypto_test_benchmark("ecdh", "derive", vector->bits, 0, "reuse", ec_derive, &context);

cleanup:
    if (!primary) {
        ec_status("ecdh", "kat", vector->bits, ret != 0 ? ret : -1, 0);
    }
    if (!mbedtls_svc_key_id_is_null(context.key)) {
        ec_status("ecdh", "destroy", vector->bits, psa_destroy_key(context.key), 0);
    }
}

static void test_ecdsa(const crypto_ec_vector_t *vector)
{
    ec_context_t context = { .vector = vector,
                             .key = MBEDTLS_SVC_KEY_ID_INIT,
                             .usage = PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_VERIFY_HASH };
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    unsigned char public_key[97];
    unsigned char invalid[96];
    size_t public_length = 0;
    size_t bytes = vector->bits / 8;
    int primary = 0;
    int ret;

    context.algorithm = PSA_ALG_ECDSA(vector->bits == 256 ? PSA_ALG_SHA_256 : PSA_ALG_SHA_384);
    ec_attributes(&attributes, &context);
    ret = psa_import_key(&attributes, vector->ecdsa_private, bytes, &context.key);
    psa_reset_key_attributes(&attributes);
    if (ec_status("ecdsa", "import", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = psa_export_public_key(context.key, public_key, sizeof(public_key), &public_length);
    if (ec_status("ecdsa", "export", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    if (public_length != 1 + 2 * bytes) {
        ret = -1;
        ec_status("ecdsa", "public_length", vector->bits, (int)public_length, (int)(1 + 2 * bytes));
        goto cleanup;
    }
    ret = ec_equal("ecdsa", "public", vector->bits, public_key, vector->ecdsa_public, public_length);
    if (ret != 0) {
        goto cleanup;
    }
    memcpy(context.output, vector->ecdsa_signature, 2 * bytes);
    context.output_length = 2 * bytes;
    ret = ec_verify(&context);
    primary = 1;
    if (ec_status("ecdsa", "kat", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    memcpy(invalid, vector->ecdsa_signature, 2 * bytes);
    memset(invalid, 0, bytes);
    ret = psa_verify_hash(context.key, context.algorithm, vector->ecdsa_hash, bytes, invalid, 2 * bytes);
    if (ec_status("ecdsa", "reject_signature", vector->bits, ret, PSA_ERROR_INVALID_SIGNATURE) != 0) {
        goto cleanup;
    }
    ret = ec_sign(&context);
    if (ec_status("ecdsa", "sign", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_verify(&context);
    if (ec_status("ecdsa", "verify_generated", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    crypto_test_benchmark("ecdsa", "keygen", vector->bits, 0, "fresh", ec_keygen, &context);
    crypto_test_benchmark("ecdsa", "sign", vector->bits, 0, "reuse", ec_sign, &context);
    crypto_test_benchmark("ecdsa", "verify", vector->bits, 0, "reuse", ec_verify, &context);

cleanup:
    if (!primary) {
        ec_status("ecdsa", "kat", vector->bits, ret != 0 ? ret : -1, 0);
    }
    if (!mbedtls_svc_key_id_is_null(context.key)) {
        ec_status("ecdsa", "destroy", vector->bits, psa_destroy_key(context.key), 0);
    }
}
#else
typedef struct {
    const crypto_ec_vector_t *vector;
    mbedtls_ecp_group group;
    mbedtls_ecp_point public_key;
    mbedtls_ecp_point peer;
    mbedtls_mpi private_key;
    mbedtls_mpi shared;
    mbedtls_mpi r;
    mbedtls_mpi s;
} ec_context_t;

static mbedtls_ecp_group_id ec_group(unsigned bits)
{
    return bits == 256 ? MBEDTLS_ECP_DP_SECP256R1 : MBEDTLS_ECP_DP_SECP384R1;
}

static void ec_init(ec_context_t *context, const crypto_ec_vector_t *vector)
{
    context->vector = vector;
    mbedtls_ecp_group_init(&context->group);
    mbedtls_ecp_point_init(&context->public_key);
    mbedtls_ecp_point_init(&context->peer);
    mbedtls_mpi_init(&context->private_key);
    mbedtls_mpi_init(&context->shared);
    mbedtls_mpi_init(&context->r);
    mbedtls_mpi_init(&context->s);
}

static void ec_free(ec_context_t *context)
{
    mbedtls_mpi_free(&context->s);
    mbedtls_mpi_free(&context->r);
    mbedtls_mpi_free(&context->shared);
    mbedtls_mpi_free(&context->private_key);
    mbedtls_ecp_point_free(&context->peer);
    mbedtls_ecp_point_free(&context->public_key);
    mbedtls_ecp_group_free(&context->group);
}

static int ec_keygen(void *argument)
{
    const ec_context_t *prepared = argument;
    mbedtls_ecp_group group;
    mbedtls_ecp_point public_key;
    mbedtls_mpi private_key;
    int ret;

    mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point_init(&public_key);
    mbedtls_mpi_init(&private_key);
    ret = mbedtls_ecp_group_load(&group, ec_group(prepared->vector->bits));
    if (ret == 0) {
        ret = mbedtls_ecp_gen_keypair(&group, &private_key, &public_key, crypto_test_random, NULL);
    }
    mbedtls_mpi_free(&private_key);
    mbedtls_ecp_point_free(&public_key);
    mbedtls_ecp_group_free(&group);
    return ret;
}

static int ec_derive(void *argument)
{
    ec_context_t *context = argument;

    return mbedtls_ecdh_compute_shared(&context->group, &context->shared, &context->peer, &context->private_key,
                                       crypto_test_random, NULL);
}

static int ec_sign(void *argument)
{
    ec_context_t *context = argument;

    return mbedtls_ecdsa_sign(&context->group, &context->r, &context->s, &context->private_key,
                              context->vector->ecdsa_hash, context->vector->bits / 8, crypto_test_random, NULL);
}

static int ec_verify(void *argument)
{
    ec_context_t *context = argument;

    return mbedtls_ecdsa_verify(&context->group, context->vector->ecdsa_hash, context->vector->bits / 8,
                                &context->public_key, &context->r, &context->s);
}

static int ec_load(ec_context_t *context, const unsigned char *private_key)
{
    int ret = mbedtls_ecp_group_load(&context->group, ec_group(context->vector->bits));

    if (ret == 0) {
        ret = mbedtls_mpi_read_binary(&context->private_key, private_key, context->vector->bits / 8);
    }
    if (ret == 0) {
        ret = mbedtls_ecp_mul(&context->group, &context->public_key, &context->private_key, &context->group.G,
                              crypto_test_random, NULL);
    }
    return ret;
}

static int ec_public_answer(const char *suite, ec_context_t *context, const unsigned char *answer)
{
    unsigned char encoded[97];
    size_t length = 0;
    size_t expected_length = 1 + 2 * (context->vector->bits / 8);
    int ret = mbedtls_ecp_point_write_binary(&context->group, &context->public_key, MBEDTLS_ECP_PF_UNCOMPRESSED,
                                             &length, encoded, sizeof(encoded));

    if (ec_status(suite, "export", context->vector->bits, ret, 0) != 0) {
        return ret;
    }
    if (length != expected_length) {
        ec_status(suite, "public_length", context->vector->bits, (int)length, (int)expected_length);
        return -1;
    }
    return ec_equal(suite, "public", context->vector->bits, encoded, answer, length);
}

static void test_ecdh(const crypto_ec_vector_t *vector)
{
    ec_context_t context;
    unsigned char shared[48];
    size_t bytes = vector->bits / 8;
    int primary = 0;
    int ret;

    ec_init(&context, vector);
    ret = ec_load(&context, vector->ecdh_private);
    if (ec_status("ecdh", "load", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_public_answer("ecdh", &context, vector->ecdh_public);
    if (ret != 0) {
        goto cleanup;
    }
    ret = mbedtls_ecp_point_read_binary(&context.group, &context.peer, vector->ecdh_peer, 1 + 2 * bytes);
    if (ec_status("ecdh", "peer", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_derive(&context);
    if (ec_status("ecdh", "derive_api", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = mbedtls_mpi_write_binary(&context.shared, shared, bytes);
    if (ec_status("ecdh", "shared_export", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    primary = 1;
    if (ec_equal("ecdh", "kat", vector->bits, shared, vector->ecdh_shared, bytes) != 0) {
        goto cleanup;
    }
    crypto_test_benchmark("ecdh", "keygen", vector->bits, 0, "fresh", ec_keygen, &context);
    crypto_test_benchmark("ecdh", "derive", vector->bits, 0, "reuse", ec_derive, &context);

cleanup:
    if (!primary) {
        ec_status("ecdh", "kat", vector->bits, ret != 0 ? ret : -1, 0);
    }
    ec_free(&context);
}

static void test_ecdsa(const crypto_ec_vector_t *vector)
{
    ec_context_t context;
    size_t bytes = vector->bits / 8;
    int primary = 0;
    int ret;

    ec_init(&context, vector);
    ret = ec_load(&context, vector->ecdsa_private);
    if (ec_status("ecdsa", "load", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_public_answer("ecdsa", &context, vector->ecdsa_public);
    if (ret != 0) {
        goto cleanup;
    }
    ret = mbedtls_mpi_read_binary(&context.r, vector->ecdsa_signature, bytes);
    if (ret == 0) {
        ret = mbedtls_mpi_read_binary(&context.s, vector->ecdsa_signature + bytes, bytes);
    }
    if (ec_status("ecdsa", "signature_import", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_verify(&context);
    primary = 1;
    if (ec_status("ecdsa", "kat", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = mbedtls_mpi_lset(&context.r, 0);
    if (ec_status("ecdsa", "invalid_signature_setup", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_verify(&context);
    if (ec_status("ecdsa", "reject_signature", vector->bits, ret, MBEDTLS_ERR_ECP_VERIFY_FAILED) != 0) {
        goto cleanup;
    }
    ret = ec_sign(&context);
    if (ec_status("ecdsa", "sign", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    ret = ec_verify(&context);
    if (ec_status("ecdsa", "verify_generated", vector->bits, ret, 0) != 0) {
        goto cleanup;
    }
    crypto_test_benchmark("ecdsa", "keygen", vector->bits, 0, "fresh", ec_keygen, &context);
    crypto_test_benchmark("ecdsa", "sign", vector->bits, 0, "reuse", ec_sign, &context);
    crypto_test_benchmark("ecdsa", "verify", vector->bits, 0, "reuse", ec_verify, &context);

cleanup:
    if (!primary) {
        ec_status("ecdsa", "kat", vector->bits, ret != 0 ? ret : -1, 0);
    }
    ec_free(&context);
}
#endif

void crypto_test_ec(void)
{
    unsigned expected = CRYPTO_TEST_USE_HW ? CRYPTO_TEST_ROUTE_PKA : 0;

    crypto_test_route_begin();
    for (size_t i = 0; i < sizeof(crypto_ec_vectors) / sizeof(crypto_ec_vectors[0]); i++) {
        test_ecdh(&crypto_ec_vectors[i]);
    }
    crypto_test_route_end("ecdh", expected);
    crypto_test_route_begin();
    for (size_t i = 0; i < sizeof(crypto_ec_vectors) / sizeof(crypto_ec_vectors[0]); i++) {
        test_ecdsa(&crypto_ec_vectors[i]);
    }
    crypto_test_route_end("ecdsa", expected);
}

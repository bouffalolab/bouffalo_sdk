/* SPDX-License-Identifier: Apache-2.0 */
#ifndef CRYPTO_TEST_H
#define CRYPTO_TEST_H

#include <stddef.h>
#include <stdint.h>
#if !defined(CRYPTO_TEST_HOST)
#include "bflb_core.h"
#endif

#ifndef CONFIG_CRYPTO_TEST_PROFILE
#define CONFIG_CRYPTO_TEST_PROFILE 0
#endif

#define CRYPTO_TEST_USE_PSA (CONFIG_CRYPTO_TEST_PROFILE == 4 || CONFIG_CRYPTO_TEST_PROFILE == 5)
#define CRYPTO_TEST_USE_HW                                                                                    \
    (CONFIG_CRYPTO_TEST_PROFILE == 1 || CONFIG_CRYPTO_TEST_PROFILE == 3 || CONFIG_CRYPTO_TEST_PROFILE == 5 || \
     CONFIG_CRYPTO_TEST_PROFILE == 6)
#define CRYPTO_TEST_GCM_SW      (CONFIG_CRYPTO_TEST_PROFILE == 6)
#define CRYPTO_TEST_BUFFER_SIZE 16384U
#define CRYPTO_TEST_OUTPUT_SIZE (CRYPTO_TEST_BUFFER_SIZE + 16U)
#define CRYPTO_TEST_ROUTE_AES   1U
#define CRYPTO_TEST_ROUTE_PKA   2U
#define CRYPTO_TEST_ROUTE_SHA   4U

extern uint8_t crypto_test_input[CRYPTO_TEST_BUFFER_SIZE];
extern uint8_t crypto_test_output[CRYPTO_TEST_OUTPUT_SIZE];
extern uint8_t crypto_test_scratch[CRYPTO_TEST_OUTPUT_SIZE];

typedef int (*crypto_test_operation_t)(void *context);

int crypto_test_check(const char *suite, const char *id, int actual, int expected);
int crypto_test_equal(const char *suite, const char *id, const void *actual, const void *expected, size_t length);
void crypto_test_skip(const char *suite, const char *id, const char *reason);
void crypto_test_benchmark(const char *suite, const char *operation, unsigned key_bits, size_t bytes,
                           const char *lifecycle, crypto_test_operation_t run, void *context);
void crypto_test_route_begin(void);
int crypto_test_route_end(const char *suite, unsigned expected_engines);
int crypto_test_random(void *context, unsigned char *output, size_t length);
void crypto_test_aes(void);
void crypto_test_aead(void);
void crypto_test_ec(void);
void crypto_test_hash(void);
void crypto_test_run(void);

#endif

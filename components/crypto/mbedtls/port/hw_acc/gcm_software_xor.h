#ifndef GCM_SOFTWARE_XOR_H
#define GCM_SOFTWARE_XOR_H

#ifdef MBEDTLS_LIBRARY_COMMON_H
#error "Software GCM XOR must be included before common.h"
#endif

#define mbedtls_xor gcm_software_original_xor
#define mbedtls_xor_no_simd gcm_software_original_xor_no_simd
#include "common.h"
#undef mbedtls_xor
#undef mbedtls_xor_no_simd

/* Word copies preserve alias safety. Check alignment before promising it to
 * the compiler; unaligned operands and tails retain byte accesses. */
static inline __attribute__((always_inline)) void gcm_software_xor_aligned(unsigned char *output,
                                                                        const unsigned char *first,
                                                                        const unsigned char *second, size_t length)
{
    size_t offset = 0;

    if ((((uintptr_t)output | (uintptr_t)first | (uintptr_t)second) & 3U) == 0U) {
        for (; length - offset >= 4U; offset += 4U) {
            uint32_t first_word;
            uint32_t second_word;
            uint32_t result;

            __builtin_memcpy(&first_word, __builtin_assume_aligned(first + offset, 4), sizeof(first_word));
            __builtin_memcpy(&second_word, __builtin_assume_aligned(second + offset, 4), sizeof(second_word));
            result = first_word ^ second_word;
            __builtin_memcpy(__builtin_assume_aligned(output + offset, 4), &result, sizeof(result));
        }
    }

    for (; offset < length; ++offset) {
        output[offset] = first[offset] ^ second[offset];
    }
}

#define mbedtls_xor gcm_software_xor_aligned
#define mbedtls_xor_no_simd gcm_software_xor_aligned

#endif

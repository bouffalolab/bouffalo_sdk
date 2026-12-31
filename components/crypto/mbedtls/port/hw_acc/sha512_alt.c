/*
 *  FIPS-180-2 compliant SHA-384/512 implementation
 *
 *  Copyright The Mbed TLS Contributors
 *  SPDX-License-Identifier: Apache-2.0
 *
 *  Licensed under the Apache License, Version 2.0 (the "License"); you may
 *  not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 *  WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 */
/*
 *  The SHA-512 Secure Hash Standard was published by NIST in 2002.
 *
 *  http://csrc.nist.gov/publications/fips/fips180-2/fips180-2.pdf
 */

#include "common.h"

#if defined(MBEDTLS_SHA512_C)

#include "mbedtls/sha512.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/error.h"

#include "mbedtls/platform.h"
#include "bflb_sec_mutex.h"

#ifdef BL618DG
#include "bl618dg_glb.h"
#endif

#ifdef CONFIG_MBEDTLS_V2
#define SHA512_VALIDATE_RET(cond)                           \
    MBEDTLS_INTERNAL_VALIDATE_RET( cond, MBEDTLS_ERR_SHA512_BAD_INPUT_DATA )
#define SHA512_VALIDATE(cond)  MBEDTLS_INTERNAL_VALIDATE( cond )
#else
#define SHA512_VALIDATE_RET(cond)                         \
    do                                                    \
    {                                                     \
        if( !( cond ) )                                   \
            return( MBEDTLS_ERR_SHA512_BAD_INPUT_DATA );  \
    } while( 0 )
#define SHA512_VALIDATE(cond)                             \
    do                                                    \
    {                                                     \
        if( !( cond ) )                                   \
            return;                                       \
    } while( 0 )
#endif

static ATTR_NOCACHE_NOINIT_RAM_SECTION struct bflb_sha512_link_ctx_s link_ctx_temp;

void mbedtls_sha512_init( mbedtls_sha512_context *ctx )
{
    SHA512_VALIDATE( ctx != NULL );

    struct bflb_device_s *sha;

    sha = bflb_device_get_by_name(BFLB_NAME_SEC_SHA);

    mbedtls_platform_zeroize( ctx, sizeof( mbedtls_sha512_context ) );
    ctx->sha = sha;

    bflb_sec_sha_mutex_take();
#ifdef BL618DG
    if (GLB_Get_Core_Type() == GLB_CORE_ID_NP) {
        bflb_group1_request_sha_access(sha);
    } else
#endif
    {
        bflb_group0_request_sha_access(sha);
    }
    bflb_sha_link_init(sha);
    bflb_sec_sha_mutex_give();
}

void mbedtls_sha512_free( mbedtls_sha512_context *ctx )
{
    if( ctx == NULL )
        return;

    mbedtls_platform_zeroize( ctx, sizeof( mbedtls_sha512_context ) );
}

void mbedtls_sha512_clone( mbedtls_sha512_context *dst,
                           const mbedtls_sha512_context *src )
{
    SHA512_VALIDATE( dst != NULL );
    SHA512_VALIDATE( src != NULL );

    *dst = *src;
}

/*
 * SHA-512 context setup
 */
int mbedtls_sha512_starts_ret( mbedtls_sha512_context *ctx, int is384 )
{
    SHA512_VALIDATE_RET( ctx != NULL );
#if !defined(MBEDTLS_SHA512_NO_SHA384)
    SHA512_VALIDATE_RET( is384 == 0 || is384 == 1 );
#else
    SHA512_VALIDATE_RET( is384 == 0 );
#endif
    if(ctx->sha == NULL)
    {
        ctx->sha = bflb_device_get_by_name(BFLB_NAME_SEC_SHA);
    }

    if (bflb_sec_sha_mutex_take() != 0) {
        return MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
    }
    bflb_sha_link_init(ctx->sha);
    memcpy(&link_ctx_temp, &ctx->link_ctx, sizeof(struct bflb_sha512_link_ctx_s));
    bflb_sha512_link_start(ctx->sha, &link_ctx_temp, is384);
    memcpy(&ctx->link_ctx, &link_ctx_temp, sizeof(struct bflb_sha512_link_ctx_s));
    if (bflb_sec_sha_mutex_give() != 0) {
        return MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
    }
    return( 0 );
}

#if !defined(MBEDTLS_DEPRECATED_REMOVED)
#ifdef CONFIG_MBEDTLS_V2
void mbedtls_sha512_starts( mbedtls_sha512_context *ctx,
                            int is384 )
{
    mbedtls_sha512_starts_ret( ctx, is384 );
}
#else
int mbedtls_sha512_starts( mbedtls_sha512_context *ctx,
                            int is384 )
{
    return mbedtls_sha512_starts_ret( ctx, is384 );
}
#endif
#endif

/*
 * SHA-512 process buffer
 */
int mbedtls_sha512_update_ret( mbedtls_sha512_context *ctx,
                               const unsigned char *input,
                               size_t ilen )
{
    int ret;

    SHA512_VALIDATE_RET( ctx != NULL );
    SHA512_VALIDATE_RET( ilen == 0 || input != NULL );

    if( ilen == 0 )
        return( 0 );

    bflb_l1c_dcache_clean_range((void *)input, ilen);
    if (bflb_sec_sha_mutex_take() != 0) {
        return MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
    }
    bflb_sha_link_init(ctx->sha);
    memcpy(&link_ctx_temp, &ctx->link_ctx, sizeof(struct bflb_sha512_link_ctx_s));
    ret = bflb_sha512_link_update(ctx->sha, &link_ctx_temp, input, ilen);
    memcpy(&ctx->link_ctx, &link_ctx_temp, sizeof(struct bflb_sha512_link_ctx_s));
    if (bflb_sec_sha_mutex_give() != 0 && ret == 0) {
        ret = MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
    }

    if( ret != 0 )
        return( MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED );

    return( 0 );
}

#if !defined(MBEDTLS_DEPRECATED_REMOVED)
#ifdef CONFIG_MBEDTLS_V2
void mbedtls_sha512_update( mbedtls_sha512_context *ctx,
                            const unsigned char *input,
                            size_t ilen )
{
    mbedtls_sha512_update_ret( ctx, input, ilen );
}
#else
int mbedtls_sha512_update( mbedtls_sha512_context *ctx,
                            const unsigned char *input,
                            size_t ilen )
{
    return mbedtls_sha512_update_ret( ctx, input, ilen );
}

#endif
#endif

/*
 * SHA-512 final digest
 */
int mbedtls_sha512_finish_ret( mbedtls_sha512_context *ctx,
                               unsigned char output[64] )
{
    int ret;

    SHA512_VALIDATE_RET( ctx != NULL );
    SHA512_VALIDATE_RET( (unsigned char *)output != NULL );

    if (bflb_sec_sha_mutex_take() != 0) {
        return MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
    }
    bflb_sha_link_init(ctx->sha);
    memcpy(&link_ctx_temp, &ctx->link_ctx, sizeof(struct bflb_sha512_link_ctx_s));
    ret = bflb_sha512_link_finish(ctx->sha, &link_ctx_temp, output);
    if (bflb_sec_sha_mutex_give() != 0 && ret == 0) {
        ret = MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED;
    }

    if( ret != 0 )
        return( MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED );

    return( 0 );
}

#if !defined(MBEDTLS_DEPRECATED_REMOVED)
#ifdef CONFIG_MBEDTLS_V2
void mbedtls_sha512_finish( mbedtls_sha512_context *ctx,
                            unsigned char output[64] )
{
    mbedtls_sha512_finish_ret( ctx, output );
}
#else
int mbedtls_sha512_finish( mbedtls_sha512_context *ctx,
                            unsigned char *output )
{
    return mbedtls_sha512_finish_ret( ctx, output );
}
#endif
#endif

#endif /* MBEDTLS_SHA512_C */

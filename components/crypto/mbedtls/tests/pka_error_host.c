/* Return and cleanup checks only; no peripheral or arithmetic emulation. */
#include "mbedtls/bignum.h"
#include "mbedtls/ecp.h"
#include "mbedtls/error.h"
#include "mbedtls/platform.h"
#include "bignum_ext.h"
#include <stdio.h>
#include <stdlib.h>

static int take_result;
static int give_result;
static int operation_result;
static int takes;
static int gives;
static int operations;
static int failures;
static int checks;
static int mpi_calls;
static int mpi_fail_at;
static int mpi_frees;
static mbedtls_mpi *helper_temp;

int bflb_sec_pka_mutex_take(void)
{
    takes++;
    return take_result;
}

int bflb_sec_pka_mutex_give(void)
{
    gives++;
    return give_result;
}

int bl_mpi_exp_mod_wo_lock(mbedtls_mpi *x, const mbedtls_mpi *a, const mbedtls_mpi *e, const mbedtls_mpi *n,
                           mbedtls_mpi *rn)
{
    (void)x;
    (void)a;
    (void)e;
    (void)n;
    (void)rn;
    operations++;
    return operation_result;
}

int mbedtls_ecp_mul_restartable_wo_lock(mbedtls_ecp_group *g, mbedtls_ecp_point *r, const mbedtls_mpi *m,
                                        const mbedtls_ecp_point *p, int (*rng)(void *, unsigned char *, size_t),
                                        void *rng_ctx, mbedtls_ecp_restart_ctx *restart)
{
    (void)g;
    (void)r;
    (void)m;
    (void)p;
    (void)rng;
    (void)rng_ctx;
    (void)restart;
    operations++;
    return operation_result;
}

int mbedtls_ecp_muladd_restartable_impl(mbedtls_ecp_group *g, mbedtls_ecp_point *r, const mbedtls_mpi *m,
                                        const mbedtls_ecp_point *p, const mbedtls_mpi *n, const mbedtls_ecp_point *q)
{
    (void)g;
    (void)r;
    (void)m;
    (void)p;
    (void)n;
    (void)q;
    operations++;
    return operation_result;
}

/* These are the unmodified wrapper bodies selected from the production source. */
#include "pka_wrappers.inc"

static int mpi_status(void)
{
    mpi_calls++;
    return mpi_calls == mpi_fail_at ? MBEDTLS_ERR_MPI_ALLOC_FAILED : 0;
}

void mbedtls_mpi_init(mbedtls_mpi *x)
{
    if (helper_temp == NULL) {
        helper_temp = x;
    }
    x->MBEDTLS_PRIVATE(s) = 1;
    x->MBEDTLS_PRIVATE(n) = 0;
    x->MBEDTLS_PRIVATE(p) = NULL;
}

void mbedtls_mpi_free(mbedtls_mpi *x)
{
    if (x == helper_temp) {
        mpi_frees++;
    }
}

int mbedtls_mpi_lset(mbedtls_mpi *x, mbedtls_mpi_sint z)
{
    (void)x;
    (void)z;
    return mpi_status();
}

int mbedtls_mpi_mul_mpi(mbedtls_mpi *x, const mbedtls_mpi *a, const mbedtls_mpi *b)
{
    (void)x;
    (void)a;
    (void)b;
    return mpi_status();
}

int mbedtls_mpi_sub_mpi(mbedtls_mpi *x, const mbedtls_mpi *a, const mbedtls_mpi *b)
{
    (void)x;
    (void)a;
    (void)b;
    return mpi_status();
}

int mbedtls_mpi_add_mpi(mbedtls_mpi *x, const mbedtls_mpi *a, const mbedtls_mpi *b)
{
    (void)x;
    (void)a;
    (void)b;
    return mpi_status();
}

int mbedtls_mpi_shift_l(mbedtls_mpi *x, size_t count)
{
    (void)x;
    (void)count;
    return mpi_status();
}

int mbedtls_mpi_set_bit(mbedtls_mpi *x, size_t pos, unsigned char val)
{
    (void)x;
    (void)pos;
    (void)val;
    return mpi_status();
}

static void check(int condition, const char *name)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL %s\n", name);
        failures++;
    }
}

int main(void)
{
    const int cases[][3] = {
        { 0, 0, 0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -123 }, { 0, -1, -123 }, { -1, -1, -123 },
    };
    mbedtls_mpi u;
    mbedtls_mpi a;
    mbedtls_mpi_uint limb = 1;

    for (int api = 0; api < 3; api++) {
        for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            take_result = cases[i][0];
            give_result = cases[i][1];
            operation_result = cases[i][2];
            takes = gives = operations = 0;
            int expected = take_result      ? MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED :
                           operation_result ? operation_result :
                           give_result      ? MBEDTLS_ERR_PLATFORM_HW_ACCEL_FAILED :
                                              0;
            int ret;
            if (api == 0) {
                ret = mbedtls_mpi_exp_mod(NULL, NULL, NULL, NULL, NULL);
            } else if (api == 1) {
                ret = mbedtls_ecp_mul_restartable(NULL, NULL, NULL, NULL, NULL, NULL, NULL);
            } else {
                ret = mbedtls_ecp_muladd_restartable(NULL, NULL, NULL, NULL, NULL, NULL, NULL);
            }
            check(ret == expected, "wrapper return and error precedence");
            check(takes == 1 && operations == !take_result && gives == !take_result,
                  "take failure blocks operation and give; acquired lock always given");
        }
    }

    mbedtls_mpi_init(&u);
    mbedtls_mpi_init(&a);
    a.MBEDTLS_PRIVATE(n) = 1;
    a.MBEDTLS_PRIVATE(p) = &limb;
    mpi_fail_at = 0;
    mpi_calls = mpi_frees = 0;
    helper_temp = NULL;
    int ret = mpi_hensel_quad_mod_inv_prime_n(&u, &a, 8);
    int total_calls = mpi_calls;
    check(ret == 0 && total_calls > 1 && mpi_frees == 1, "helper success cleanup");
    for (int at = 1; at <= total_calls; at++) {
        mpi_fail_at = at;
        mpi_calls = mpi_frees = 0;
        helper_temp = NULL;
        ret = mpi_hensel_quad_mod_inv_prime_n(&u, &a, 8);
        check(ret == MBEDTLS_ERR_MPI_ALLOC_FAILED, "helper propagates captured error");
        check(mpi_calls == at && mpi_frees == 1, "helper stops and frees temporary");
    }
    printf("PKA_ERROR_HOST checks=%d failures=%d helper_calls=%d\n", checks, failures, total_calls);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

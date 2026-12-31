#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "mbedtls/entropy.h"
#if defined(CONFIG_MBEDTLS_V2)
#include "mbedtls/entropy_poll.h"
#else
#include "entropy_poll.h"
#endif

static int hal_result;
static size_t hal_prefix;
static uintptr_t irq_flags;
static unsigned int irq_saved;
static unsigned int irq_restored;
static unsigned int hal_calls;
static int baseline;

uintptr_t bflb_irq_save(void)
{
    irq_saved++;
    return irq_flags;
}

void bflb_irq_restore(uintptr_t flags)
{
    assert(flags == irq_flags);
    irq_restored++;
}

int bflb_trng_readlen(uint8_t *output, uint32_t len)
{
    size_t written = hal_result == 0 ? len : hal_prefix;

    assert(irq_saved == 1 && irq_restored == 0);
    assert(written <= len);
    hal_calls++;
    if (len == 0) {
        return 0;
    }
    if (written != 0) {
        memset(output, 0x5a, written);
    }
    return hal_result;
}

static void run_case(int result, size_t prefix, size_t len)
{
    unsigned char output[66];
    size_t olen = 123;
    int ret;

    hal_result = result;
    hal_prefix = prefix;
    irq_saved = 0;
    irq_restored = 0;
    hal_calls = 0;
    memset(output, 0xa5, sizeof(output));

    ret = mbedtls_hardware_poll(NULL, len == 0 ? NULL : output + 1, len, &olen);
    assert(irq_saved == 1 && irq_restored == 1 && hal_calls == 1);
    assert(output[0] == 0xa5 && output[65] == 0xa5);
    if (result == 0 || len == 0 || baseline) {
        assert(ret == 0 && olen == len);
    } else {
        assert(ret == MBEDTLS_ERR_ENTROPY_SOURCE_FAILED && olen == 0);
    }
    if (result == 0 && len != 0) {
        for (size_t i = 1; i <= len; i++) {
            assert(output[i] == 0x5a);
        }
    }
}

int main(int argc, char **argv)
{
    baseline = argc == 2 && strcmp(argv[1], "baseline") == 0;
    for (unsigned int i = 0; i < 2; i++) {
        irq_flags = i == 0 ? 0 : 0x35;
        run_case(0, 0, 64);
        run_case(-19, 0, 64);
        run_case(-110, 32, 64);
        run_case(1, 0, 64);
        run_case(0, 0, 0);
        run_case(0, 0, 64);
    }
    printf("PASS: entropy %s return contracts, 12 cases\n", baseline ? "baseline" : "fixed");
    return 0;
}

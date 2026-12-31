#include "common.h"

#include "bflb_sec_trng.h"

#if defined(MBEDTLS_ENTROPY_C)

#include "mbedtls/entropy.h"

#if defined(MBEDTLS_ENTROPY_HARDWARE_ALT)
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    int ret;
    uintptr_t flag;

    (void)data;
    *olen = 0;
    flag = bflb_irq_save();
    ret = bflb_trng_readlen(output, len);
    bflb_irq_restore(flag);

    if (ret != 0) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }

    *olen = len;
    return 0;
}
#endif

#endif /* MBEDTLS_ENTROPY_C */

#include <stdint.h>
#include <stdio.h>

#include "bflb_sec_trng.h"

/* POSIX random() returns a value in the range 0..2^31-1 (2147483647) */
#define RANDOM_MAX 2147483647

static uint32_t g_random_seed = 1;

/* Software PRNG fallback, used when the hardware random source read fails */
static long random_soft(void)
{
    /* Simplest linear congruential generator, still limited to 31 bits */
    g_random_seed = (g_random_seed * 1103515245 + 12345) & RANDOM_MAX;
    return (long)g_random_seed;
}

/*
 * Read a 32-bit random word from the security engine TRNG and trim it to the
 * 31-bit non-negative value required by POSIX; return -1 on failure.
 *
 * The security engine is shared with the Wi-Fi stack, so interrupts are
 * masked while reading to keep the register access sequence intact. Use
 * bflb_irq_save()/bflb_irq_restore() instead of an RTOS critical section:
 * libc cannot depend on FreeRTOS, and this file may be called before the
 * scheduler starts.
 */
static long random_hw(void)
{
    uint32_t value;
    uintptr_t flag;
    int ret;

    flag = bflb_irq_save();
    ret = bflb_trng_readlen((uint8_t *)&value, sizeof(value));
    bflb_irq_restore(flag);

    if (ret != 0) {
        return -1;
    }

    return (long)(value & RANDOM_MAX);
}

/*
 * Set the seed. It only affects the software fallback sequence used when the
 * hardware source is unavailable.
 */
void srandom(unsigned seed)
{
    g_random_seed = seed ? seed : 1; /* POSIX: treat seed 0 as 1 */
}

/* Return a random value between 0 and 2147483647 */
long random(void)
{
    long value = random_hw();

    if (value < 0) {
        printf("[W] random: hardware random source failed, fall back to software random\r\n");
        return random_soft();
    }

    return value;
}

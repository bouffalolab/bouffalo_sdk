#include "bflb_clock.h"
#include "bflb_sec_trng.h"
#include "hardware/sec_eng_reg.h"

#define BFLB_PUT_LE32TOBYTES(p, val) \
    {                                \
        p[0] = val & 0xff;           \
        p[1] = (val >> 8) & 0xff;    \
        p[2] = (val >> 16) & 0xff;   \
        p[3] = (val >> 24) & 0xff;   \
    }

#if defined(BL702) || defined(BL602) || defined(BL702L)
#define BFLB_SEC_ENG_BASE ((uint32_t)0x40004000)
#elif defined(BL616) || defined(BL616CL) || defined(BL602P)
#define BFLB_SEC_ENG_BASE ((uint32_t)0x20004000)
#elif defined(BL618DG)
#define BFLB_SEC_ENG_BASE ((uint32_t)0x20080000)
#endif

/*
 * The TRNG is part of SEC_ENG. On BL616/BL616CL/BL602P/BL618DG CGEN1 bit 4 is
 * GLB_CGEN_S1_SEC_ENG; bit 3 gates the separate SEC debug logic and is left
 * disabled by the low-power clock setup. BL602/BL702/BL702L do not name the
 * individual gates, and PERIPHERAL_CLOCK_SEC_ENABLE() programs both.
 */
#if defined(BL616) || defined(BL616CL) || defined(BL602P) || defined(BL618DG)
#define SEC_ENG_CLOCK_GATE_MASK (1 << 4)
#else
#define SEC_ENG_CLOCK_GATE_MASK ((1 << 3) | (1 << 4))
#endif

static bool bflb_trng_clock_is_enabled(void)
{
    return (getreg32(BFLB_GLB_CGEN1_BASE) & SEC_ENG_CLOCK_GATE_MASK) == SEC_ENG_CLOCK_GATE_MASK;
}

int bflb_trng_read(struct bflb_device_s *dev, uint8_t data[32])
{
#ifdef romapi_bflb_trng_read
    return romapi_bflb_trng_read(dev, data);
#else
    uint32_t regval;
    uint32_t reg_base;
    uint64_t start_time;
    uint8_t *p = (uint8_t *)data;

    /*
     * The security engine returns stale register values when its clock is
     * gated, so fail instead of handing out bogus random data.
     */
    if (!bflb_trng_clock_is_enabled()) {
        return -ENODEV;
    }

    reg_base = BFLB_SEC_ENG_BASE;

    /* enable trng */
    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval |= SEC_ENG_SE_TRNG_0_EN;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval |= SEC_ENG_SE_TRNG_0_INT_CLR_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    /* busy will be set to 1 after trigger, the gap is 1T */
    __ASM volatile("nop");
    __ASM volatile("nop");
    __ASM volatile("nop");
    __ASM volatile("nop");

    start_time = bflb_mtimer_get_time_ms();
    while (getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET) & SEC_ENG_SE_TRNG_0_BUSY) {
        if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
            return -ETIMEDOUT;
        }
    }

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval |= SEC_ENG_SE_TRNG_0_INT_CLR_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval |= SEC_ENG_SE_TRNG_0_TRIG_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    /* busy will be set to 1 after trigger, the gap is 1T */
    __ASM volatile("nop");
    __ASM volatile("nop");
    __ASM volatile("nop");
    __ASM volatile("nop");

    start_time = bflb_mtimer_get_time_ms();
    while (getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET) & SEC_ENG_SE_TRNG_0_BUSY) {
        if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
            return -ETIMEDOUT;
        }
    }

    /* copy trng value */
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_0_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_1_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_2_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_3_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_4_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_5_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_6_OFFSET));
    p += 4;
    BFLB_PUT_LE32TOBYTES(p, getreg32(reg_base + SEC_ENG_SE_TRNG_0_DOUT_7_OFFSET));
    p += 4;

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval &= ~SEC_ENG_SE_TRNG_0_TRIG_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval |= SEC_ENG_SE_TRNG_0_DOUT_CLR_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval &= ~SEC_ENG_SE_TRNG_0_DOUT_CLR_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    /* disable trng */
    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval &= ~SEC_ENG_SE_TRNG_0_EN;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    regval = getreg32(reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);
    regval |= SEC_ENG_SE_TRNG_0_INT_CLR_1T;
    putreg32(regval, reg_base + SEC_ENG_SE_TRNG_0_CTRL_0_OFFSET);

    return 0;
#endif
}

int bflb_trng_readlen(uint8_t *data, uint32_t len)
{
#ifdef romapi_bflb_trng_readlen
    return romapi_bflb_trng_readlen(data, len);
#else
    uint8_t tmp_buf[32];
    uint32_t readlen = 0;
    uint32_t i = 0, cnt = 0;
    int ret;

    while (readlen < len) {
        ret = bflb_trng_read(NULL, tmp_buf);
        if (ret != 0) {
            return ret;
        }

        cnt = len - readlen;

        if (cnt > sizeof(tmp_buf)) {
            cnt = sizeof(tmp_buf);
        }

        for (i = 0; i < cnt; i++) {
            data[readlen + i] = tmp_buf[i];
        }

        readlen += cnt;
    }

    return 0;
#endif
}

__WEAK long random(void)
{
#ifdef romapi_random
    return romapi_random();
#else
    uint32_t data[8];
    uintptr_t flag;

    flag = bflb_irq_save();
    bflb_trng_read(NULL, (uint8_t *)data);
    bflb_irq_restore(flag);

    return data[0];
#endif
}

int bflb_group0_request_trng_access(struct bflb_device_s *dev)
{
#ifdef romapi_bflb_group0_request_trng_access
    return romapi_bflb_group0_request_trng_access(dev);
#else
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + SEC_ENG_SE_CTRL_PROT_RD_OFFSET);
    if (((regval >> 4) & 0x03) == 0x03) {
        putreg32(0x02, reg_base + SEC_ENG_SE_TRNG_0_CTRL_PROT_OFFSET);

        regval = getreg32(reg_base + SEC_ENG_SE_CTRL_PROT_RD_OFFSET);
        if (((regval >> 4) & 0x03) == 0x01) {
            return 0;
        }
    }

    return -1;
#endif
}

int bflb_group1_request_trng_access(struct bflb_device_s *dev)
{
#ifdef romapi_bflb_group1_request_trng_access
    return romapi_bflb_group1_request_trng_access(dev);
#else
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + SEC_ENG_SE_CTRL_PROT_RD_OFFSET);
    if (((regval >> 4) & 0x03) == 0x03) {
        putreg32(0x04, reg_base + SEC_ENG_SE_TRNG_0_CTRL_PROT_OFFSET);

        regval = getreg32(reg_base + SEC_ENG_SE_CTRL_PROT_RD_OFFSET);
        if (((regval >> 4) & 0x03) == 0x02) {
            return 0;
        }
    }

    return -1;
#endif
}

void bflb_group0_release_trng_access(struct bflb_device_s *dev)
{
#ifdef romapi_bflb_group0_release_trng_access
    romapi_bflb_group0_release_trng_access(dev);
#else
    uint32_t reg_base;

    reg_base = dev->reg_base;

    putreg32(0x06, reg_base + SEC_ENG_SE_TRNG_0_CTRL_PROT_OFFSET);
#endif
}

void bflb_group1_release_trng_access(struct bflb_device_s *dev)
{
#ifdef romapi_bflb_group1_release_trng_access
    romapi_bflb_group1_release_trng_access(dev);
#else
    uint32_t reg_base;

    reg_base = dev->reg_base;

    putreg32(0x06, reg_base + SEC_ENG_SE_TRNG_0_CTRL_PROT_OFFSET);
#endif
}

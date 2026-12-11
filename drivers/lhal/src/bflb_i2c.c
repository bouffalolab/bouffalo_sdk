#include "bflb_i2c.h"
#include "bflb_clock.h"
#include "hardware/i2c_reg.h"

#define PUT_UINT32_LE(field, value)            \
    do {                                       \
        (field)[0] = (uint8_t)((value) >> 0);  \
        (field)[1] = (uint8_t)((value) >> 8);  \
        (field)[2] = (uint8_t)((value) >> 16); \
        (field)[3] = (uint8_t)((value) >> 24); \
    } while (0)

#if !(defined(BL616CL) || defined(BL602P))
__UNUSED static void bflb_i2c_addr_config(struct bflb_device_s *dev, uint16_t slaveaddr, uint8_t *subaddr,
                                          uint8_t subaddr_size, bool is_addr_10bit)
{
    uint32_t regval;
    uint32_t reg_base;
    uint32_t subaddr_offset;
    uint8_t subaddr_idx;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
    if (subaddr_size > 0) {
        regval |= I2C_CR_I2C_SUB_ADDR_EN;
        regval &= ~I2C_CR_I2C_SUB_ADDR_BC_MASK;
        regval |= ((subaddr_size - 1) << I2C_CR_I2C_SUB_ADDR_BC_SHIFT);
    } else {
        regval &= ~I2C_CR_I2C_SUB_ADDR_EN;
    }
    putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
    subaddr_idx = 0;
    while (subaddr_idx < subaddr_size) {
        subaddr_offset = subaddr_idx & ~3;
        if (subaddr_idx + 1 >= subaddr_size) {
            regval = subaddr[subaddr_idx];
            putreg32(regval, reg_base + I2C_SUB_ADDR_OFFSET + subaddr_offset);
            break;
        } else if (subaddr_idx + 2 >= subaddr_size) {
            regval = subaddr[subaddr_idx] | (subaddr[subaddr_idx + 1] << 8);
            putreg32(regval, reg_base + I2C_SUB_ADDR_OFFSET + subaddr_offset);
            break;
        } else if (subaddr_idx + 3 >= subaddr_size) {
            regval = subaddr[subaddr_idx] | (subaddr[subaddr_idx + 1] << 8) | (subaddr[subaddr_idx + 2] << 16);
            putreg32(regval, reg_base + I2C_SUB_ADDR_OFFSET + subaddr_offset);
            break;
        } else if (subaddr_idx + 4 >= subaddr_size) {
            regval = subaddr[subaddr_idx] | (subaddr[subaddr_idx + 1] << 8) | (subaddr[subaddr_idx + 2] << 16) |
                     (subaddr[subaddr_idx + 3] << 24);
            putreg32(regval, reg_base + I2C_SUB_ADDR_OFFSET + subaddr_offset);
            break;
        } else {
            regval = subaddr[subaddr_idx] | (subaddr[subaddr_idx + 1] << 8) | (subaddr[subaddr_idx + 2] << 16) |
                     (subaddr[subaddr_idx + 3] << 24);
            putreg32(regval, reg_base + I2C_SUB_ADDR_OFFSET + subaddr_offset);
            subaddr_idx += 4;
        }
    }

    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
    regval &= ~I2C_CR_I2C_SLV_ADDR_MASK;
    regval |= (slaveaddr << I2C_CR_I2C_SLV_ADDR_SHIFT);
#if !defined(BL602) && !defined(BL702)
    if (is_addr_10bit) {
        regval |= I2C_CR_I2C_10B_ADDR_EN;
    } else {
        regval &= ~I2C_CR_I2C_10B_ADDR_EN;
    }
#endif
    putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
}
#endif

static inline void bflb_i2c_set_dir(struct bflb_device_s *dev, bool is_in)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);

    if (is_in) {
        regval |= I2C_CR_I2C_PKT_DIR;
    } else {
        regval &= ~I2C_CR_I2C_PKT_DIR;
    }
    putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
}

static inline void bflb_i2c_set_datalen(struct bflb_device_s *dev, uint16_t data_len)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

#if defined(BL618DG)
    regval = getreg32(reg_base + I2C_PKT_LEN_OFFSET);
#else
    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
#endif
    regval &= ~I2C_CR_I2C_PKT_LEN_MASK;
    regval |= ((data_len - 1) << I2C_CR_I2C_PKT_LEN_SHIFT) & I2C_CR_I2C_PKT_LEN_MASK;
#if defined(BL618DG)
    putreg32(regval, reg_base + I2C_PKT_LEN_OFFSET);
#else
    putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
#endif
}

__UNUSED static void bflb_i2c_set_frequence(struct bflb_device_s *dev, uint32_t freq)
{
    uint32_t regval;
    uint32_t reg_base;
    int32_t phase, phase0, phase1, phase2, phase3;
    int32_t bias;

    reg_base = dev->reg_base;

    phase = (bflb_clk_get_peripheral_clock(BFLB_DEVICE_TYPE_I2C, dev->idx) + freq / 2) / freq;
    if (freq <= 100 * 1000) {
        /* when SCL clock <= 100KHz, duty cycle is default 50%  */
        phase0 = (phase + 2) / 4;
        phase1 = phase0;
        phase2 = phase / 2 - phase0;
        phase3 = phase - phase0 - phase1 - phase2;
    } else {
        /* when SCL clock > 100KHz, duty cycle isdefault 33% */
        phase0 = (phase + 2) / 3;
        phase1 = (phase + 3) / 6;
        phase2 = (phase + 1) / 3 - phase1;
        phase3 = phase - phase0 - phase1 - phase2;
    }

    /* calculate rectify phase when de-glitch or clock-stretching is enabled */
    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
    if ((regval & I2C_CR_I2C_DEG_EN) && (regval & I2C_CR_I2C_SCL_SYNC_EN)) {
        bias = (regval & I2C_CR_I2C_DEG_CNT_MASK) >> I2C_CR_I2C_DEG_CNT_SHIFT;
        bias += 1;
    } else {
        bias = 0;
    }
    if (regval & I2C_CR_I2C_SCL_SYNC_EN) {
        bias += 3;
    }

    /* value should decrement one before write to register */
    phase0 = (phase0 <= 0) ? 1 : phase0;
    phase1 = (phase1 <= bias) ? (bias + 1) : phase1;
    phase2 = (phase2 <= 0) ? 1 : phase2;
    phase3 = (phase3 <= 0) ? 1 : phase3;
    /* only 8bit is available for phase0~3 in register */
    phase0 = (phase0 >= 256) ? 256 : phase0;
    phase1 = (phase1 >= 256) ? 256 : phase1;
    phase2 = (phase2 >= 256) ? 256 : phase2;
    phase3 = (phase0 >= 256) ? 256 : phase3;

    /* calculate data phase */
    regval = (phase0 - 1) << I2C_CR_I2C_PRD_D_PH_0_SHIFT;
    regval |= (((phase1 - bias - 1) <= 0) ? 1 : (phase1 - bias - 1))
              << I2C_CR_I2C_PRD_D_PH_1_SHIFT; /* data phase1 must not be 0 */
    regval |= (phase2 - 1) << I2C_CR_I2C_PRD_D_PH_2_SHIFT;
    regval |= (phase3 - 1) << I2C_CR_I2C_PRD_D_PH_3_SHIFT;
    putreg32(regval, reg_base + I2C_PRD_DATA_OFFSET);
    /* calculate start phase */
    regval = (phase0 - 1) << I2C_CR_I2C_PRD_S_PH_0_SHIFT;
    regval |= (((phase0 + phase3 - 1) >= 256) ? 255 : (phase0 + phase3 - 1)) << I2C_CR_I2C_PRD_S_PH_1_SHIFT;
    regval |= (((phase1 + phase2 - 1) >= 256) ? 255 : (phase1 + phase2 - 1)) << I2C_CR_I2C_PRD_S_PH_2_SHIFT;
    regval |= (phase3 - 1) << I2C_CR_I2C_PRD_S_PH_3_SHIFT;
    putreg32(regval, reg_base + I2C_PRD_START_OFFSET);
    /* calculate stop phase */
    regval = (phase0 - 1) << I2C_CR_I2C_PRD_P_PH_0_SHIFT;
    regval |= (((phase1 + phase2 - 1) >= 256) ? 255 : (phase1 + phase2 - 1)) << I2C_CR_I2C_PRD_P_PH_1_SHIFT;
    regval |= (phase0 - 1) << I2C_CR_I2C_PRD_P_PH_2_SHIFT;
    regval |= (phase3 - 1) << I2C_CR_I2C_PRD_P_PH_3_SHIFT;
    putreg32(regval, reg_base + I2C_PRD_STOP_OFFSET);
}

static inline bool bflb_i2c_isbusy(struct bflb_device_s *dev)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_BUS_BUSY_OFFSET);

    if (regval & I2C_STS_I2C_BUS_BUSY) {
        return true;
    }

    return false;
}

static inline bool bflb_i2c_isend(struct bflb_device_s *dev)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);

    if (regval & I2C_END_INT) {
        return true;
    }

    return false;
}

static inline bool bflb_i2c_isnak(struct bflb_device_s *dev)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);

    if (regval & I2C_NAK_INT) {
        return true;
    }

    return false;
}

static inline void bflb_i2c_enable(struct bflb_device_s *dev)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
    regval |= I2C_CR_I2C_M_EN;
    putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
}

static inline void bflb_i2c_disable(struct bflb_device_s *dev)
{
    uint32_t regval;
    uint32_t reg_base;
    uint64_t start_time;

    reg_base = dev->reg_base;

    start_time = bflb_mtimer_get_time_ms();
    while (1) {
        regval = getreg32(reg_base + I2C_INT_STS_OFFSET);
        if (regval & (I2C_INTSTS_ARB | I2C_INTSTS_NACK | I2C_INTSTS_FER)) {
            if (regval & I2C_INTSTS_END) {
                break;
            } else {
                if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                    break;
                }
            }
        } else {
            break;
        }
    }

    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
    regval &= ~I2C_CR_I2C_M_EN;
    putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
    /* Clear I2C fifo */
    regval = getreg32(reg_base + I2C_FIFO_CONFIG_0_OFFSET);
    regval |= I2C_TX_FIFO_CLR;
    regval |= I2C_RX_FIFO_CLR;
    putreg32(regval, reg_base + I2C_FIFO_CONFIG_0_OFFSET);
    /* Clear I2C interrupt status */
    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);
    regval |= I2C_CR_I2C_END_CLR;
    regval |= I2C_CR_I2C_NAK_CLR;
    regval |= I2C_CR_I2C_ARB_CLR;
#if (defined(BL616CL) || defined(BL602P))
    regval |= I2C_CR_I2C_M_TO_CLR;
    regval |= I2C_CR_I2C_RES_CLR;
    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
    /* M_TO_CLR needs a manual 1->0 sequence on BL616CL */
    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);
    regval &= ~I2C_CR_I2C_M_TO_CLR;
#endif
    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
}

static inline bool bflb_i2c_isenable(struct bflb_device_s *dev)
{
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
    if (regval & I2C_CR_I2C_M_EN) {
        return true;
    }

    return false;
}

__UNUSED static int bflb_i2c_write_bytes(struct bflb_device_s *dev, uint8_t *data, uint32_t len)
{
    uint32_t reg_base;
    uint32_t temp = 0;
    uint8_t *tmp_buf;
    uint64_t start_time;
    uint32_t int_status;

    reg_base = dev->reg_base;
    tmp_buf = data;
    while (len >= 4) {
        for (uint8_t i = 0; i < 4; i++) {
            temp += (tmp_buf[i] << ((i % 4) * 8));
        }
        tmp_buf += 4;
        len -= 4;
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_TX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
            int_status = getreg32(reg_base + I2C_INT_STS_OFFSET);
            if (int_status & I2C_INTSTS_ARB) {
                return -EAGAIN;
            }
            if (int_status & I2C_INTSTS_NACK) {
                return -ENXIO;
            }
            if (int_status & I2C_INTSTS_FER) {
                return -EIO;
            }
        }
        putreg32(temp, reg_base + I2C_FIFO_WDATA_OFFSET);
        if (!bflb_i2c_isenable(dev)) {
            bflb_i2c_enable(dev);
        }
        temp = 0;
    }

    if (len > 0) {
        for (uint8_t i = 0; i < len; i++) {
            temp += (tmp_buf[i] << ((i % 4) * 8));
        }
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_TX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
            int_status = getreg32(reg_base + I2C_INT_STS_OFFSET);
            if (int_status & I2C_INTSTS_ARB) {
                return -EAGAIN;
            }
            if (int_status & I2C_INTSTS_NACK) {
                return -ENXIO;
            }
            if (int_status & I2C_INTSTS_FER) {
                return -EIO;
            }
        }
        putreg32(temp, reg_base + I2C_FIFO_WDATA_OFFSET);
        if (!bflb_i2c_isenable(dev)) {
            bflb_i2c_enable(dev);
        }
    }

    start_time = bflb_mtimer_get_time_ms();
    while (bflb_i2c_isbusy(dev) || !bflb_i2c_isend(dev)) {
        if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
            return -ETIMEDOUT;
        }
    }
    int_status = getreg32(reg_base + I2C_INT_STS_OFFSET);
    if (int_status & I2C_INTSTS_ARB) {
        return -EAGAIN;
    }
    if (int_status & I2C_INTSTS_NACK) {
        return -ENXIO;
    }
    if (int_status & I2C_INTSTS_FER) {
        return -EIO;
    }
    bflb_i2c_disable(dev);

    return 0;
}

__UNUSED static int bflb_i2c_read_bytes(struct bflb_device_s *dev, uint8_t *data, uint32_t len)
{
    uint32_t reg_base;
    uint32_t temp = 0;
    uint8_t *tmp_buf;
    uint64_t start_time;
    uint32_t int_status;

    reg_base = dev->reg_base;
    tmp_buf = data;

    bflb_i2c_enable(dev);

    while (len >= 4) {
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_RX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
            int_status = getreg32(reg_base + I2C_INT_STS_OFFSET);
            if (int_status & I2C_INTSTS_ARB) {
                return -EAGAIN;
            }
            if (int_status & I2C_INTSTS_NACK) {
                return -ENXIO;
            }
            if (int_status & I2C_INTSTS_FER) {
                return -EIO;
            }
        }
        temp = getreg32(reg_base + I2C_FIFO_RDATA_OFFSET);
        PUT_UINT32_LE(tmp_buf, temp);
        tmp_buf += 4;
        len -= 4;
    }

    if (len > 0) {
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_RX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
            int_status = getreg32(reg_base + I2C_INT_STS_OFFSET);
            if (int_status & I2C_INTSTS_ARB) {
                return -EAGAIN;
            }
            if (int_status & I2C_INTSTS_NACK) {
                return -ENXIO;
            }
            if (int_status & I2C_INTSTS_FER) {
                return -EIO;
            }
        }
        temp = getreg32(reg_base + I2C_FIFO_RDATA_OFFSET);

        for (uint8_t i = 0; i < len; i++) {
            tmp_buf[i] = (temp >> (i * 8)) & 0xff;
        }
    }

    start_time = bflb_mtimer_get_time_ms();
    while (bflb_i2c_isbusy(dev) || !bflb_i2c_isend(dev)) {
        if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
            return -ETIMEDOUT;
        }
    }
    int_status = getreg32(reg_base + I2C_INT_STS_OFFSET);
    if (int_status & I2C_INTSTS_ARB) {
        return -EAGAIN;
    }
    if (int_status & I2C_INTSTS_NACK) {
        return -ENXIO;
    }
    if (int_status & I2C_INTSTS_FER) {
        return -EIO;
    }
    bflb_i2c_disable(dev);

    return 0;
}

#if (defined(BL616CL) || defined(BL602P))
__UNUSED static int bflb_i2c_write_bytes_restart(struct bflb_device_s *dev, uint8_t *data, uint32_t len)
{
    uint32_t reg_base;
    uint32_t temp = 0;
    uint8_t *tmp_buf;
    uint64_t start_time;

    reg_base = dev->reg_base;
    tmp_buf = data;
    while (len >= 4) {
        for (uint8_t i = 0; i < 4; i++) {
            temp += (tmp_buf[i] << ((i % 4) * 8));
        }
        tmp_buf += 4;
        len -= 4;
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_TX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
        }
        putreg32(temp, reg_base + I2C_FIFO_WDATA_OFFSET);
        temp = 0;
    }

    if (len > 0) {
        for (uint8_t i = 0; i < len; i++) {
            temp += (tmp_buf[i] << ((i % 4) * 8));
        }
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_TX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
        }
        putreg32(temp, reg_base + I2C_FIFO_WDATA_OFFSET);
    }

    return 0;
}

__UNUSED static int bflb_i2c_read_bytes_restart(struct bflb_device_s *dev, uint8_t *data, uint32_t len)
{
    uint32_t reg_base;
    uint32_t temp = 0;
    uint8_t *tmp_buf;
    uint64_t start_time;

    reg_base = dev->reg_base;
    tmp_buf = data;

    while (len >= 4) {
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_RX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
        }
        temp = getreg32(reg_base + I2C_FIFO_RDATA_OFFSET);
        PUT_UINT32_LE(tmp_buf, temp);
        tmp_buf += 4;
        len -= 4;
    }

    if (len > 0) {
        start_time = bflb_mtimer_get_time_ms();
        while ((getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_RX_FIFO_CNT_MASK) == 0) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
        }
        temp = getreg32(reg_base + I2C_FIFO_RDATA_OFFSET);

        for (uint8_t i = 0; i < len; i++) {
            tmp_buf[i] = (temp >> (i * 8)) & 0xff;
        }
    }

    return 0;
}

__UNUSED static int bflb_i2c_transfer_restart(struct bflb_device_s *dev, struct bflb_i2c_msg_s *msgs, int count)
{
    uint32_t restart_cnt = 0;
    uint32_t restart_index = 0;
    uint32_t reg_base;
    uint32_t regval;
    uint32_t i;
    uint64_t start_time;
    int ret = 0;

    for (i = 0; i < count; i++) {
        if (msgs[i].flags & I2C_M_RESTART) {
            restart_cnt++;
        }
    }

    if (restart_cnt > 7) {
        restart_cnt = 7;
    }

    bflb_i2c_disable(dev);

    reg_base = dev->reg_base;
    regval = getreg32(reg_base + I2C_RE_S_CFG5_OFFSET);
    regval &= ~I2C_CR_I2C_RE_START_NUM_MASK;
    regval |= (restart_cnt << I2C_CR_I2C_RE_START_NUM_SHIFT);
    regval |= I2C_CR_I2C_RE_START_NO_TRIG;

    if (restart_cnt) {
        regval |= I2C_CR_I2C_RE_START_EN;
    } else {
        regval &= ~I2C_CR_I2C_RE_START_EN;
    }
    putreg32(regval, reg_base + I2C_RE_S_CFG5_OFFSET);

    for (i = 0; i < count; i++) {
        if (i < 2 && !(msgs[i].flags & I2C_M_RESTART)) {
            if (msgs[i].flags & I2C_M_TEN) {
                regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
                regval |= I2C_CR_I2C_10B_ADDR_EN;
                putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
            } else {
                regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
                regval &= ~I2C_CR_I2C_10B_ADDR_EN;
                putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
            }

            regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
            regval &= ~I2C_CR_I2C_SLV_ADDR_MASK;
            regval |= ((msgs[i].addr << I2C_CR_I2C_SLV_ADDR_SHIFT) & I2C_CR_I2C_SLV_ADDR_MASK);
            putreg32(regval, reg_base + I2C_CONFIG_OFFSET);

            if (msgs[i].flags & I2C_M_NOSTOP) {
                regval = getreg32(reg_base + I2C_CONFIG_1_OFFSET);
                regval |= I2C_CR_I2C_SUB_ADDR_EN;
                regval &= ~I2C_CR_I2C_SUB_ADDR_BC_MASK;
                regval |= (((msgs[i].length - 1) << I2C_CR_I2C_SUB_ADDR_BC_SHIFT) & I2C_CR_I2C_SUB_ADDR_BC_MASK);
                putreg32(regval, reg_base + I2C_CONFIG_1_OFFSET);
                i++;
            } else {
                regval = getreg32(reg_base + I2C_CONFIG_1_OFFSET);
                regval &= ~I2C_CR_I2C_SUB_ADDR_EN;
                putreg32(regval, reg_base + I2C_CONFIG_1_OFFSET);
            }

            if (msgs[i].length > 1024) {
                return -EINVAL;
            }

            bflb_i2c_set_datalen(dev, msgs[i].length);
            if (msgs[i].flags & I2C_M_READ) {
                bflb_i2c_set_dir(dev, 1);
            } else {
                bflb_i2c_set_dir(dev, 0);
            }
        } else {
            if (msgs[i].flags & I2C_M_RESTART) {
                if (msgs[i].flags & I2C_M_TEN) {
                    regval = getreg32(reg_base + I2C_CONFIG_1_OFFSET);
                    regval |= (I2C_CR_I2C_10B_ADDR_EN_RE_START1 << restart_index);
                    putreg32(regval, reg_base + I2C_CONFIG_1_OFFSET);
                } else {
                    regval = getreg32(reg_base + I2C_CONFIG_1_OFFSET);
                    regval &= ~(I2C_CR_I2C_10B_ADDR_EN_RE_START1 << restart_index);
                    putreg32(regval, reg_base + I2C_CONFIG_1_OFFSET);
                }

                regval = getreg32(reg_base + I2C_RE_S_CFG0_OFFSET + 0x4 * (restart_index / 3));
                regval &= ~(I2C_CR_I2C_SLV_ADDR_RE_START1_MASK << (10 * (restart_index % 3)));
                regval |= ((msgs[i].addr & I2C_CR_I2C_SLV_ADDR_RE_START1_MASK) << (10 * (restart_index % 3)));
                putreg32(regval, reg_base + I2C_RE_S_CFG0_OFFSET + 0x4 * (restart_index / 3));

                if (msgs[i].flags & I2C_M_NOSTOP) {
                    regval = getreg32(reg_base + I2C_RE_S_CFG0_OFFSET + 0x4 * (restart_index / 2));
                    regval |= (I2C_CR_I2C_SUB_ADDR_EN_RE_START1 << (restart_index % 2));
                    putreg32(regval, reg_base + I2C_RE_S_CFG0_OFFSET + 0x4 * (restart_index / 2));

                    regval = getreg32(reg_base + I2C_RE_S_CFG4_OFFSET + (restart_index < 3 ? 0 : 0x4));
                    regval &= ~(0xf << ((20 + 4 * restart_index) % 32));
                    regval |= (((msgs[i].length - 1) & 0xf) << ((20 + 4 * restart_index) % 32));
                    putreg32(regval, reg_base + I2C_RE_S_CFG4_OFFSET + (restart_index < 3 ? 0 : 0x4));
                    i++;
                } else {
                    regval = getreg32(reg_base + I2C_RE_S_CFG0_OFFSET + 0x4 * (restart_index / 2));
                    regval &= ~(I2C_CR_I2C_SUB_ADDR_EN_RE_START1 << (restart_index % 2));
                    putreg32(regval, reg_base + I2C_RE_S_CFG0_OFFSET + 0x4 * (restart_index / 2));
                }

                if (msgs[i].length > 1024) {
                    return -EINVAL;
                }

                regval = getreg32(reg_base + I2C_RE_S_CFG2_OFFSET + 0x4 * ((restart_index + 1) / 3));
                regval &= ~(I2C_CR_I2C_PKT_LEN_RE_START3_MASK << (10 * ((restart_index + 1) % 3)));
                regval |=
                    (((msgs[i].length - 1) & I2C_CR_I2C_PKT_LEN_RE_START3_MASK) << (10 * ((restart_index + 1) % 3)));
                putreg32(regval, reg_base + I2C_RE_S_CFG2_OFFSET + 0x4 * ((restart_index + 1) / 3));

                if (msgs[i].flags & I2C_M_READ) {
                    regval = getreg32(reg_base + I2C_RE_S_CFG5_OFFSET);
                    regval |= (I2C_CR_I2C_PKT_DIR_RE_START1 << restart_index);
                    putreg32(regval, reg_base + I2C_RE_S_CFG5_OFFSET);
                } else {
                    regval = getreg32(reg_base + I2C_RE_S_CFG5_OFFSET);
                    regval &= ~(I2C_CR_I2C_PKT_DIR_RE_START1 << restart_index);
                    putreg32(regval, reg_base + I2C_RE_S_CFG5_OFFSET);
                }
                restart_index++;
            }
        }
    }

    for (i = 0; i < count; i++) {
        if (msgs[i].flags & I2C_M_DMA) {
            bflb_i2c_enable(dev);
            return 0;
        }
    }

    for (i = 0; i < count; i++) {
        if (msgs[i].flags & I2C_M_INT) {
            if (msgs[0].flags & I2C_M_READ) {
                bflb_i2c_int_mask(dev, I2C_INTEN_RX_FIFO, false);
                bflb_i2c_enable(dev);
                return 0;
            } else {
                bflb_i2c_int_mask(dev, I2C_INTEN_TX_FIFO, false);
                bflb_i2c_enable(dev);
                return 0;
            }
        }
    }

    for (i = 0; i < count; i++) {
        if (i < 2 && !(msgs[i].flags & I2C_M_RESTART)) {
            if (msgs[i].flags & I2C_M_NOSTOP) {
                ret = bflb_i2c_write_bytes_restart(dev, msgs[i].buffer, msgs[i].length);
                if(ret < 0) {
                    return ret;
                }
                bflb_i2c_enable(dev);
                i++;
            }
            if (msgs[i].flags & I2C_M_READ) {
                bflb_i2c_enable(dev);
                ret = bflb_i2c_read_bytes_restart(dev, msgs[i].buffer, msgs[i].length);
                if(ret < 0) {
                    return ret;
                }
            } else {
                ret = bflb_i2c_write_bytes_restart(dev, msgs[i].buffer, msgs[i].length);
                if(ret < 0) {
                    return ret;
                }
                bflb_i2c_enable(dev);
            }
        } else {
            if (msgs[i].flags & I2C_M_RESTART) {
                if (msgs[i].flags & I2C_M_NOSTOP) {
                    ret = bflb_i2c_write_bytes_restart(dev, msgs[i].buffer, msgs[i].length);
                    if(ret < 0) {
                        return ret;
                    }
                    bflb_i2c_enable(dev);
                    i++;
                }
                if (msgs[i].flags & I2C_M_READ) {
                    bflb_i2c_enable(dev);
                    ret = bflb_i2c_read_bytes_restart(dev, msgs[i].buffer, msgs[i].length);
                    if(ret < 0) {
                        return ret;
                    }
                } else {
                    ret = bflb_i2c_write_bytes_restart(dev, msgs[i].buffer, msgs[i].length);
                    if(ret < 0) {
                        return ret;
                    }
                    bflb_i2c_enable(dev);
                }
            }
        }
    }

    if (msgs[i - 1].flags & I2C_M_READ) {
        start_time = bflb_mtimer_get_time_ms();
        while (bflb_i2c_isbusy(dev) || !bflb_i2c_isend(dev)) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
        }
        bflb_i2c_disable(dev);
    } else {
        start_time = bflb_mtimer_get_time_ms();
        while (bflb_i2c_isbusy(dev) || !bflb_i2c_isend(dev) || bflb_i2c_isnak(dev)) {
            if ((bflb_mtimer_get_time_ms() - start_time) > 100) {
                return -ETIMEDOUT;
            }
        }
        bflb_i2c_disable(dev);
    }

    return 0;
}
#endif

void bflb_i2c_init(struct bflb_device_s *dev, uint32_t frequency)
{
#ifdef romapi_bflb_i2c_init
    romapi_bflb_i2c_init(dev, frequency);
#else
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    bflb_i2c_disable(dev);

    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);

    regval |= (I2C_CR_I2C_END_MASK | I2C_CR_I2C_TXF_MASK | I2C_CR_I2C_RXF_MASK | I2C_CR_I2C_NAK_MASK |
               I2C_CR_I2C_ARB_MASK | I2C_CR_I2C_FER_MASK);
#if (defined(BL616CL) || defined(BL602P))
    regval |= I2C_CR_I2C_M_TO_INT_MASK;
    regval |= I2C_CR_RES_MASK;
#endif

    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);

    bflb_i2c_set_frequence(dev, frequency);
#endif
}

void bflb_i2c_deinit(struct bflb_device_s *dev)
{
#ifdef romapi_bflb_i2c_deinit
    romapi_bflb_i2c_deinit(dev);
#else
    uint32_t regval;
    uint32_t reg_base;

    reg_base = dev->reg_base;

    bflb_i2c_disable(dev);

    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);

    regval |= (I2C_CR_I2C_END_MASK | I2C_CR_I2C_TXF_MASK | I2C_CR_I2C_RXF_MASK | I2C_CR_I2C_NAK_MASK |
               I2C_CR_I2C_ARB_MASK | I2C_CR_I2C_FER_MASK);
#if (defined(BL616CL) || defined(BL602P))
    regval |= I2C_CR_I2C_M_TO_INT_MASK;
    regval |= I2C_CR_RES_MASK;
#endif

    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
#endif
}

void bflb_i2c_link_txdma(struct bflb_device_s *dev, bool enable)
{
#ifdef romapi_bflb_i2c_link_txdma
    romapi_bflb_i2c_link_txdma(dev, enable);
#else
    uint32_t reg_base;
    uint32_t regval;

    reg_base = dev->reg_base;
    regval = getreg32(reg_base + I2C_FIFO_CONFIG_0_OFFSET);
    if (enable) {
        regval |= I2C_DMA_TX_EN;
    } else {
        regval &= ~I2C_DMA_TX_EN;
    }
    putreg32(regval, reg_base + I2C_FIFO_CONFIG_0_OFFSET);
#endif
}

void bflb_i2c_link_rxdma(struct bflb_device_s *dev, bool enable)
{
#ifdef romapi_bflb_i2c_link_rxdma
    romapi_bflb_i2c_link_rxdma(dev, enable);
#else
    uint32_t reg_base;
    uint32_t regval;

    reg_base = dev->reg_base;
    regval = getreg32(reg_base + I2C_FIFO_CONFIG_0_OFFSET);
    if (enable) {
        regval |= I2C_DMA_RX_EN;
    } else {
        regval &= ~I2C_DMA_RX_EN;
    }
    putreg32(regval, reg_base + I2C_FIFO_CONFIG_0_OFFSET);
#endif
}

int bflb_i2c_transfer(struct bflb_device_s *dev, struct bflb_i2c_msg_s *msgs, int count)
{
#ifdef romapi_bflb_i2c_transfer
    return romapi_bflb_i2c_transfer(dev, msgs, count);
#else
    int ret = 0;

#if (defined(BL616CL) || defined(BL602P))
    if (count > 0) {
        if ((count > 2) && ((msgs[2].flags & I2C_M_RESTART) == 0)) {
            return -EINVAL;
        }
        ret = bflb_i2c_transfer_restart(dev, msgs, count);
        if (ret < 0) {
            return ret;
        }
    }
#else
    uint32_t i;
    uint16_t subaddr_size = 0;
    bool is_addr_10bit = false;

    if (count > 2) {
        return -EINVAL;
    }

    bflb_i2c_disable(dev);

    for (i = 0; i < count; i++) {
        if (msgs[i].flags & I2C_M_TEN) {
            is_addr_10bit = true;
        } else {
            is_addr_10bit = false;
        }
        if (msgs[i].flags & I2C_M_NOSTOP) {
            subaddr_size = msgs[i].length;
            bflb_i2c_addr_config(dev, msgs[i].addr, msgs[i].buffer, subaddr_size, is_addr_10bit);
            i++;
        } else {
            subaddr_size = 0;
            bflb_i2c_addr_config(dev, msgs[i].addr, msgs[i].buffer, subaddr_size, is_addr_10bit);
        }
#if defined(BL618DG)
        if (msgs[i].length > 4096) {
#else
        if (msgs[i].length > 256) {
#endif
            return -EINVAL;
        }
        bflb_i2c_set_datalen(dev, msgs[i].length);
        if (msgs[i].flags & I2C_M_READ) {
            bflb_i2c_set_dir(dev, 1);
            if (msgs[i].flags & I2C_M_INT) {
                bflb_i2c_int_mask(dev, I2C_INTEN_RX_FIFO, false);
                bflb_i2c_enable(dev);
            } else if (msgs[i].flags & I2C_M_DMA) {
                bflb_i2c_enable(dev);
            } else {
                ret = bflb_i2c_read_bytes(dev, msgs[i].buffer, msgs[i].length);
                if (ret < 0) {
                    return ret;
                }
            }
        } else {
            bflb_i2c_set_dir(dev, 0);
            if (msgs[i].flags & I2C_M_INT) {
                bflb_i2c_int_mask(dev, I2C_INTEN_TX_FIFO, false);
                bflb_i2c_enable(dev);
            } else if (msgs[i].flags & I2C_M_DMA) {
                bflb_i2c_enable(dev);
            } else {
                ret = bflb_i2c_write_bytes(dev, msgs[i].buffer, msgs[i].length);
                if (ret < 0) {
                    return ret;
                }
            }
        }
    }
#endif
    return 0;
#endif
}

int bflb_i2c_fifo_write(struct bflb_device_s *dev, uint8_t *data, uint32_t count)
{
#ifdef romapi_bflb_i2c_fifo_write
    return romapi_bflb_i2c_fifo_write(dev, data, count);
#else
    uint32_t reg_base;
    uint32_t idx_tx = 0;
    uint32_t temp;

    reg_base = dev->reg_base;
    while (1) {
        if (idx_tx >= count) {
            return idx_tx;
        } else {
            if (getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_TX_FIFO_CNT_MASK) {
                temp = 0;
                for (uint32_t i = 0; i < 4; i++) {
                    temp |= (data[idx_tx] << (i * 8));
                    idx_tx++;
                    if (idx_tx >= count) {
                        break;
                    }
                }
                putreg32(temp, reg_base + I2C_FIFO_WDATA_OFFSET);
            } else {
                return idx_tx;
            }
        }
    }
#endif
}

int bflb_i2c_fifo_read(struct bflb_device_s *dev, uint8_t *data, uint32_t count)
{
#ifdef romapi_bflb_i2c_fifo_read
    return romapi_bflb_i2c_fifo_read(dev, data, count);
#else
    uint32_t reg_base;
    uint32_t idx_rx = 0;
    uint32_t temp;

    reg_base = dev->reg_base;
    while (1) {
        if (idx_rx >= count) {
            return idx_rx;
        } else {
            if (getreg32(reg_base + I2C_FIFO_CONFIG_1_OFFSET) & I2C_RX_FIFO_CNT_MASK) {
                temp = getreg32(reg_base + I2C_FIFO_RDATA_OFFSET);
                for (uint32_t i = 0; i < 4; i++) {
                    data[idx_rx] = (temp >> (i * 8)) & 0xFF;
                    idx_rx++;
                    if (idx_rx >= count) {
                        break;
                    }
                }
            } else {
                return idx_rx;
            }
        }
    }
#endif
}

void bflb_i2c_int_mask(struct bflb_device_s *dev, uint32_t int_type, bool mask)
{
#ifdef romapi_bflb_i2c_int_mask
    romapi_bflb_i2c_int_mask(dev, int_type, mask);
#else
    uint32_t reg_base;
    uint32_t regval;

    reg_base = dev->reg_base;
    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);
    regval &= ~((int_type & I2C_INTEN_ALL) << 8);
    if (mask) {
        regval |= (int_type & I2C_INTEN_ALL) << 8;
    }
    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
#endif
}

void bflb_i2c_int_clear(struct bflb_device_s *dev, uint32_t int_clear)
{
#ifdef romapi_bflb_i2c_int_clear
    romapi_bflb_i2c_int_clear(dev, int_clear);
#else
    uint32_t reg_base;
    uint32_t regval;

    reg_base = dev->reg_base;
    regval = getreg32(reg_base + I2C_INT_STS_OFFSET);
#if !(defined(BL616CL) || defined(BL602P))
    regval |= (int_clear & I2C_INTCLR_ALL) << 16;
    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
#else
    regval |= (int_clear & I2C_INTCLR_ALL) << 15;
    putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
    if (int_clear & I2C_INTCLR_TIMEOUT) {
        regval = getreg32(reg_base + I2C_INT_STS_OFFSET);
        regval &= ~I2C_CR_I2C_M_TO_CLR;
        putreg32(regval, reg_base + I2C_INT_STS_OFFSET);
    }
#endif

#endif
}

uint32_t bflb_i2c_get_intstatus(struct bflb_device_s *dev)
{
#ifdef romapi_bflb_i2c_get_intstatus
    return romapi_bflb_i2c_get_intstatus(dev);
#else
    uint32_t reg_base;

    reg_base = dev->reg_base;
    return (getreg32(reg_base + I2C_INT_STS_OFFSET) & I2C_INTSTS_ALL);
#endif
}

int bflb_i2c_feature_control(struct bflb_device_s *dev, int cmd, size_t arg)
{
#ifdef romapi_bflb_i2c_feature_control
    return romapi_bflb_i2c_feature_control(dev, cmd, arg);
#else
    int ret = 0;
    uint32_t reg_base;
    uint32_t regval;
    struct bflb_i2c_timing_s *timing;

    reg_base = dev->reg_base;
    switch (cmd) {
        case I2C_CMD_SET_SCL_SYNC:
            regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
            if (arg == 0) {
                regval &= ~I2C_CR_I2C_SCL_SYNC_EN;
            } else {
                regval |= I2C_CR_I2C_SCL_SYNC_EN;
            }
            putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
            break;
        case I2C_CMD_SET_DEGLITCH_CNT:
            regval = getreg32(reg_base + I2C_CONFIG_OFFSET);
            regval &= ~I2C_CR_I2C_DEG_CNT_MASK;
            if (arg == 0) {
                regval &= ~I2C_CR_I2C_DEG_EN;
            } else {
                regval |= I2C_CR_I2C_DEG_EN;
                regval |= (arg << I2C_CR_I2C_DEG_CNT_SHIFT);
            }
            putreg32(regval, reg_base + I2C_CONFIG_OFFSET);
            break;
        case I2C_CMD_SET_TIMING:
            timing = (struct bflb_i2c_timing_s *)arg;
            regval = getreg32(reg_base + I2C_PRD_DATA_OFFSET);
            regval &= ~I2C_CR_I2C_PRD_D_PH_0_MASK;
            regval |= (timing->data_phase0 << I2C_CR_I2C_PRD_D_PH_0_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_D_PH_1_MASK;
            regval |= (timing->data_phase1 << I2C_CR_I2C_PRD_D_PH_1_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_D_PH_2_MASK;
            regval |= (timing->data_phase2 << I2C_CR_I2C_PRD_D_PH_2_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_D_PH_3_MASK;
            regval |= (timing->data_phase3 << I2C_CR_I2C_PRD_D_PH_3_SHIFT);
            putreg32(regval, reg_base + I2C_PRD_DATA_OFFSET);
            regval = getreg32(reg_base + I2C_PRD_START_OFFSET);
            regval &= ~I2C_CR_I2C_PRD_S_PH_0_MASK;
            regval |= (timing->start_phase0 << I2C_CR_I2C_PRD_S_PH_0_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_S_PH_1_MASK;
            regval |= (timing->start_phase1 << I2C_CR_I2C_PRD_S_PH_1_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_S_PH_2_MASK;
            regval |= (timing->start_phase2 << I2C_CR_I2C_PRD_S_PH_2_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_S_PH_3_MASK;
            regval |= (timing->start_phase3 << I2C_CR_I2C_PRD_S_PH_3_SHIFT);
            putreg32(regval, reg_base + I2C_PRD_START_OFFSET);
            regval = getreg32(reg_base + I2C_PRD_STOP_OFFSET);
            regval &= ~I2C_CR_I2C_PRD_P_PH_0_MASK;
            regval |= (timing->stop_phase0 << I2C_CR_I2C_PRD_P_PH_0_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_P_PH_1_MASK;
            regval |= (timing->stop_phase1 << I2C_CR_I2C_PRD_P_PH_1_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_P_PH_2_MASK;
            regval |= (timing->stop_phase2 << I2C_CR_I2C_PRD_P_PH_2_SHIFT);
            regval &= ~I2C_CR_I2C_PRD_P_PH_3_MASK;
            regval |= (timing->stop_phase3 << I2C_CR_I2C_PRD_P_PH_3_SHIFT);
            putreg32(regval, reg_base + I2C_PRD_STOP_OFFSET);
            break;
        case I2C_CMD_GET_TIMING:
            timing = (struct bflb_i2c_timing_s *)arg;
            regval = getreg32(reg_base + I2C_PRD_DATA_OFFSET);
            timing->data_phase0 = (regval & I2C_CR_I2C_PRD_D_PH_0_MASK) >> I2C_CR_I2C_PRD_D_PH_0_SHIFT;
            timing->data_phase1 = (regval & I2C_CR_I2C_PRD_D_PH_1_MASK) >> I2C_CR_I2C_PRD_D_PH_1_SHIFT;
            timing->data_phase2 = (regval & I2C_CR_I2C_PRD_D_PH_2_MASK) >> I2C_CR_I2C_PRD_D_PH_2_SHIFT;
            timing->data_phase3 = (regval & I2C_CR_I2C_PRD_D_PH_3_MASK) >> I2C_CR_I2C_PRD_D_PH_3_SHIFT;
            regval = getreg32(reg_base + I2C_PRD_START_OFFSET);
            timing->start_phase0 = (regval & I2C_CR_I2C_PRD_S_PH_0_MASK) >> I2C_CR_I2C_PRD_S_PH_0_SHIFT;
            timing->start_phase1 = (regval & I2C_CR_I2C_PRD_S_PH_1_MASK) >> I2C_CR_I2C_PRD_S_PH_1_SHIFT;
            timing->start_phase2 = (regval & I2C_CR_I2C_PRD_S_PH_2_MASK) >> I2C_CR_I2C_PRD_S_PH_2_SHIFT;
            timing->start_phase3 = (regval & I2C_CR_I2C_PRD_S_PH_3_MASK) >> I2C_CR_I2C_PRD_S_PH_3_SHIFT;
            regval = getreg32(reg_base + I2C_PRD_STOP_OFFSET);
            timing->stop_phase0 = (regval & I2C_CR_I2C_PRD_P_PH_0_MASK) >> I2C_CR_I2C_PRD_P_PH_0_SHIFT;
            timing->stop_phase1 = (regval & I2C_CR_I2C_PRD_P_PH_1_MASK) >> I2C_CR_I2C_PRD_P_PH_1_SHIFT;
            timing->stop_phase2 = (regval & I2C_CR_I2C_PRD_P_PH_2_MASK) >> I2C_CR_I2C_PRD_P_PH_2_SHIFT;
            timing->stop_phase3 = (regval & I2C_CR_I2C_PRD_P_PH_3_MASK) >> I2C_CR_I2C_PRD_P_PH_3_SHIFT;
            break;
#if (defined(BL616CL) || defined(BL602P))
        case I2C_CMD_SET_TIMEOUT_VALUE:
            regval = getreg32(reg_base + I2C_FIFO_CONFIG_0_OFFSET);
            regval &= ~I2C_CR_I2C_M_TO_POP_VALUE_MASK;
            regval |= ((arg << I2C_CR_I2C_M_TO_POP_VALUE_SHIFT) & I2C_CR_I2C_M_TO_POP_VALUE_MASK);
            putreg32(regval, reg_base + I2C_FIFO_CONFIG_0_OFFSET);
            break;
        case I2C_CMD_READ_HW_VERSION:
            regval = getreg32(reg_base + I2C_HW_VERSION_OFFSET);
            ret = (regval & I2C_HW_VERSION_MASK) >> I2C_HW_VERSION_SHIFT;
            break;
        case I2C_CMD_READ_SW_USAGE:
            regval = getreg32(reg_base + I2C_SW_USAGE_OFFSET);
            ret = (regval & I2C_SW_USAGE_MASK) >> I2C_SW_USAGE_SHIFT;
            break;
        case I2C_CMD_WRITE_SW_USAGE:
            regval = getreg32(reg_base + I2C_SW_USAGE_OFFSET);
            regval &= ~I2C_SW_USAGE_MASK;
            regval |= ((arg << I2C_SW_USAGE_SHIFT) & I2C_SW_USAGE_MASK);
            putreg32(regval, reg_base + I2C_SW_USAGE_OFFSET);
            break;
#endif
        default:
            ret = -EPERM;
            break;
    }
    return ret;
#endif
}

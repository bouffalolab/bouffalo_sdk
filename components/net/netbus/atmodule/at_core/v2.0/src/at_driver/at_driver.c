#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "at_main.h"
#include "at_core.h"
#include "at_driver.h"
#include "bflb_gpio.h"
#include "bl616_glb_gpio.h"
#include "bflb_clock.h"
#include "bflb_i2c.h"
#include "hardware/i2c_reg.h"
#include "bflb_spi.h"
#include "bflb_adc.h"
#include "bflb_pwm_v2.h"
#include "bflb_mtimer.h"
#include "FreeRTOS.h"
#include "timers.h"
#include "task.h"
#ifdef CONFIG_ATMODULE_SPI_DMA
#include "at_spi_dma.h"
#endif

#define INVALID AT_RESULT_WITH_SUB_CODE(AT_SUB_PARA_VALUE_INVALID)
#define IO_FAIL AT_RESULT_WITH_SUB_CODE(AT_SUB_IO_ERROR)
#define UNAVAILABLE AT_RESULT_WITH_SUB_CODE(AT_SUB_UNSUPPORT_CMD)
#define ALT_FLAGS (GPIO_ALTERNATE | GPIO_PULLUP | GPIO_SMT_EN | GPIO_DRV_1)

static struct bflb_device_s *gpio, *spi, *pwm;
static uint8_t data[256];
static struct {
    struct bflb_device_s *dev;
    uint8_t scl, sda;
} i2c[2];
static int spi_pins[4];
static bool spi_configured;
static unsigned int spi_cmd_bytes, spi_addr_bytes, spi_order;
static uint8_t pwm_pins[4], pwm_count;
static uint16_t pwm_period, pwm_duty[4];

static bool number(const char *s, uint32_t max, uint32_t *out)
{
    uint32_t n = 0;
    unsigned base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        base = 16;
    }
    if (!*s) {
        return false;
    }
    while (*s) {
        unsigned digit = (unsigned char)*s++ - '0';
        if (digit > 9 && base == 16) {
            unsigned c = ((unsigned char)s[-1] | 32);
            if (c < 'a' || c > 'f') {
                return false;
            }
            digit = c - 'a' + 10;
        }
        if (digit >= base || digit > max || n > (max - digit) / base) {
            return false;
        }
        n = n * base + digit;
    }
    *out = n;
    return true;
}

static bool pin_free(int pin)
{
    return GLB_GPIO_Pad_LeadOut_Sts(pin) != RESET &&
           bflb_gpio_feature_control(gpio, GPIO_CMD_GET_GPIO_FUN, pin) == GPIO_FUNC_GPIO;
}

static bool receive(uint8_t *buf, unsigned length)
{
    static const char prompt[] = AT_CMD_MSG_OK AT_CMD_MSG_WAIT_DATA;
    if (at_write_data_without_filter((uint8_t *)prompt, sizeof(prompt) - 1) != sizeof(prompt) - 1) {
        return false;
    }
    while (length) {
        int n = AT_CMD_DATA_RECV(buf, length);
        if (n <= 0 || (unsigned)n > length) {
            return false;
        }
        buf += n;
        length -= n;
    }
    return true;
}

static bool report_hex(const char *prefix, const uint8_t *buf, unsigned n)
{
    static const char hex[] = "0123456789abcdef";
    char line[64];
    size_t prefix_len = strlen(prefix);
    if (at_write_data_without_filter((uint8_t *)prefix, prefix_len) != (int)prefix_len) {
        return false;
    }
    while (n) {
        unsigned chunk = n > sizeof(line) / 2 ? sizeof(line) / 2 : n;
        for (unsigned i = 0; i < chunk; i++) {
            line[i * 2] = hex[buf[i] >> 4];
            line[i * 2 + 1] = hex[buf[i] & 15];
        }
        if (at_write_data_without_filter((uint8_t *)line, chunk * 2) != (int)(chunk * 2)) {
            return false;
        }
        buf += chunk;
        n -= chunk;
    }
    return at_write_data_without_filter((uint8_t *)"\r\n", 2) == 2;
}

static bool i2c_fast_timing(uint32_t clock, uint32_t hz, uint32_t config, struct bflb_i2c_timing_s *timing)
{
    /* The four data phases divide the input clock. Round up to avoid exceeding hz. */
    uint32_t cycles = clock / hz + (clock % hz != 0);
    uint32_t high = cycles / 3, low = cycles - high;
    uint32_t p0 = low / 2, p1 = (high + 1) / 2, p2 = high / 2, p3 = low - p0;
    uint32_t bias = 0;
    if (config & I2C_CR_I2C_SCL_SYNC_EN) {
        bias = 3;
        if (config & I2C_CR_I2C_DEG_EN) {
            bias += 1 + ((config & I2C_CR_I2C_DEG_CNT_MASK) >> I2C_CR_I2C_DEG_CNT_SHIFT);
        }
    }
    /* Phase 1 includes the SCL synchronizer delay; its register must be nonzero. */
    if (!p0 || p1 < bias + 2 || !p2 || !p3 || low > 256 || high > 256) {
        return false;
    }
    *timing = (struct bflb_i2c_timing_s) {
        .data_phase0 = p0 - 1, .data_phase1 = p1 - bias - 1, .data_phase2 = p2 - 1, .data_phase3 = p3 - 1,
        .start_phase0 = p0 - 1, .start_phase1 = low - 1, .start_phase2 = high - 1, .start_phase3 = p3 - 1,
        .stop_phase0 = p0 - 1, .stop_phase1 = high - 1, .stop_phase2 = p0 - 1, .stop_phase3 = p3 - 1
    };
    return true;
}

static void i2c_release(unsigned port)
{
    if (i2c[port].dev) {
        bflb_i2c_deinit(i2c[port].dev);
        bflb_gpio_deinit(gpio, i2c[port].scl);
        bflb_gpio_deinit(gpio, i2c[port].sda);
        i2c[port].dev = NULL;
    }
}

static int i2c_init(int argc, const char **argv)
{
    uint32_t port, scl, sda, clk;
    if (!number(argv[0], 1, &port)) {
        return INVALID;
    }
    if (argc == 1) {
        i2c_release(port);
        return AT_RESULT_CODE_OK;
    }
    /* Both BL616 I2C functions route SCL to even pads and SDA to odd pads. */
    if (argc != 4 || !number(argv[1], GPIO_PIN_MAX - 1, &scl) || (scl & 1) ||
        !number(argv[2], GPIO_PIN_MAX - 1, &sda) || !(sda & 1) ||
        !number(argv[3], 1000000, &clk) || !clk) {
        return INVALID;
    }
    if (((!i2c[port].dev || scl != i2c[port].scl) && !pin_free(scl)) ||
        ((!i2c[port].dev || sda != i2c[port].sda) && !pin_free(sda))) {
        return IO_FAIL;
    }
    struct bflb_device_s *dev = bflb_device_get_by_name(port ? "i2c1" : "i2c0");
    if (!dev) {
        return UNAVAILABLE;
    }
    uint32_t clock = bflb_clk_get_peripheral_clock(BFLB_DEVICE_TYPE_I2C, dev->idx);
    if (!clock || (uint64_t)clk * 1024 < clock) {
        return INVALID;
    }
    if (port == 1) {
        PERIPHERAL_CLOCK_I2C1_ENABLE();
    }
    struct bflb_i2c_timing_s timing;
    if (clk > 400000 && !i2c_fast_timing(clock, clk, getreg32(dev->reg_base + I2C_CONFIG_OFFSET), &timing)) {
        return INVALID;
    }
    i2c_release(port);
    i2c[port].scl = scl;
    i2c[port].sda = sda;
    i2c[port].dev = dev;
    uint32_t function = port ? GPIO_FUNC_I2C1 : GPIO_FUNC_I2C0;
    bflb_gpio_init(gpio, scl, function | ALT_FLAGS);
    bflb_gpio_init(gpio, sda, function | ALT_FLAGS);
    bflb_i2c_init(dev, clk > 400000 ? 400000 : clk);
    if (clk > 400000 && bflb_i2c_feature_control(dev, I2C_CMD_SET_TIMING, (size_t)&timing) != 0) {
        i2c_release(port);
        return IO_FAIL;
    }
    return AT_RESULT_CODE_OK;
}

enum i2c_op { READ, WRITE_DATA, WRITE_BYTES };

static int i2c_transfer(const char **argv, enum i2c_op op)
{
    uint32_t port, addr, len, value;
    if (!number(argv[0], 1, &port) || !number(argv[1], 0x7bff, &addr) ||
        (addr > 0x7f && addr < 0x7800) ||
        !number(argv[2], op == WRITE_BYTES ? 4 : sizeof(data), &len) || !len) {
        return INVALID;
    }
    if (op == WRITE_BYTES && !number(argv[3], UINT32_MAX >> (8 * (4 - len)), &value)) {
        return INVALID;
    }
    if (!i2c[port].dev) {
        return IO_FAIL;
    }
    if (op == WRITE_BYTES) {
        for (unsigned i = 0; i < len; i++) {
            data[len - 1 - i] = value >> (i * 8);
        }
    } else if (op == WRITE_DATA && !receive(data, len)) {
        return IO_FAIL;
    }
    struct bflb_i2c_msg_s msg = { .addr = addr & 1023, .flags = op == READ ? I2C_M_READ : I2C_M_WRITE,
                                  .length = len, .buffer = data };
    if (addr > 127) {
        msg.flags |= I2C_M_TEN;
    }
    if (bflb_i2c_transfer(i2c[port].dev, &msg, 1) < 0) {
        return IO_FAIL;
    }
    if (op == READ && !report_hex("+DRVI2CRD:", data, len)) {
        return IO_FAIL;
    }
    return AT_RESULT_CODE_OK;
}

static int i2c_read(int argc, const char **argv) { return i2c_transfer(argv, READ); }
static int i2c_write(int argc, const char **argv) { return i2c_transfer(argv, WRITE_DATA); }
static int i2c_bytes(int argc, const char **argv) { return i2c_transfer(argv, WRITE_BYTES); }

static int spi_gpio(int argc, const char **argv)
{
    /* SPI0 pads repeat SS, SCLK, MISO, MOSI with the board's default swap setting. */
    static const uint8_t signal[] = {3, 2, 1, 0};
    int pins[4];
    if (spi) {
        return IO_FAIL;
    }
    for (unsigned i = 0; i < 4; i++) {
        uint32_t pin;
        if ((i == 1 || i == 3) && !strcmp(argv[i], "-1")) {
            pins[i] = -1;
        } else if (!number(argv[i], GPIO_PIN_MAX - 1, &pin) || pin % 4 != signal[i]) {
            return INVALID;
        } else {
            if (!pin_free(pin)) {
                return IO_FAIL;
            }
            pins[i] = pin;
        }
    }
    memcpy(spi_pins, pins, sizeof(pins));
    spi_configured = true;
    return AT_RESULT_CODE_OK;
}

static int spi_init(int argc, const char **argv)
{
    uint32_t clk, mode, cmd_bits, addr_bits, dma, order = 0;
    if (!number(argv[0], 40000000, &clk)) {
        return INVALID;
    }
    if (argc == 1 && !clk) {
        if (spi) {
#ifdef CONFIG_ATMODULE_SPI_DMA
            at_spi_dma_close(spi);
#endif
            bflb_spi_deinit(spi);
            for (unsigned i = 0; i < 4; i++) {
                if (spi_pins[i] >= 0) {
                    bflb_gpio_deinit(gpio, spi_pins[i]);
                }
            }
            spi = NULL;
        }
        return AT_RESULT_CODE_OK;
    }
    if (!spi_configured || spi || argc < 5 || !clk || !number(argv[1], 3, &mode) ||
        !number(argv[2], 16, &cmd_bits) || !number(argv[3], 64, &addr_bits) ||
        !number(argv[4], 2, &dma) || (argc == 6 && !number(argv[5], 3, &order))) {
        return INVALID;
    }
#ifndef CONFIG_ATMODULE_SPI_DMA
    if (dma) return UNAVAILABLE;
#endif
    if ((cmd_bits % 8) || (addr_bits % 8)) {
        return UNAVAILABLE;
    }
    for (unsigned i = 0; i < 4; i++) {
        if (spi_pins[i] >= 0 && !pin_free(spi_pins[i])) {
            return IO_FAIL;
        }
    }
    struct bflb_device_s *dev = bflb_device_get_by_name("spi0");
    if (!dev) {
        return UNAVAILABLE;
    }
    unsigned bus = bflb_clk_get_peripheral_clock(BFLB_DEVICE_TYPE_SPI, dev->idx);
    if (clk > bus / 2 || (uint64_t)clk * 512 < bus) {
        return INVALID;
    }
#ifdef CONFIG_ATMODULE_SPI_DMA
    if (dma && !at_spi_dma_open(dma)) return IO_FAIL;
#endif
    struct bflb_spi_config_s cfg = { .freq = clk, .role = SPI_ROLE_MASTER, .mode = mode,
        .data_width = SPI_DATA_WIDTH_8BIT, .bit_order = SPI_BIT_MSB, .byte_order = SPI_BYTE_MSB };
    for (unsigned i = 0; i < 3; i++) {
        if (spi_pins[i] >= 0) {
            bflb_gpio_init(gpio, spi_pins[i], GPIO_FUNC_SPI0 | ALT_FLAGS);
        }
    }
    if (spi_pins[3] >= 0) {
        bflb_gpio_set(gpio, spi_pins[3]);
        bflb_gpio_init(gpio, spi_pins[3], GPIO_OUTPUT | GPIO_PULLUP | GPIO_DRV_1);
    }
    bflb_spi_init(dev, &cfg);
    spi = dev;
    spi_cmd_bytes = cmd_bits / 8;
    spi_addr_bytes = addr_bits / 8;
    spi_order = order;
    return AT_RESULT_CODE_OK;
}

static uint8_t reverse_byte(uint8_t b)
{
    b = (b >> 4) | (b << 4);
    b = ((b & 0xcc) >> 2) | ((b & 0x33) << 2);
    return ((b & 0xaa) >> 1) | ((b & 0x55) << 1);
}

static int spi_transfer(int argc, const char **argv, bool read)
{
    uint8_t local_rx[74];
    uint8_t *tx = data, *rx = local_rx;
    unsigned max_payload = 64;
#ifdef CONFIG_ATMODULE_SPI_DMA
    bool use_dma = at_spi_dma_get_buffers(&tx, &rx);
    if (use_dma) {
        max_payload = AT_SPI_DMA_MAX_PAYLOAD;
    }
#endif
    uint32_t len, cmd = 0, addr = 0;
    uint32_t clen = spi_cmd_bytes, alen = spi_addr_bytes;
    if ((argc != 1 && argc != 3 && argc != 5) || !number(argv[0], max_payload, &len) || (read && !len)) {
        return INVALID;
    }
    if (argc >= 3 && !(argc == 5 && !*argv[1] && !*argv[2]) &&
        (!number(argv[2], 2, &clen) || !number(argv[1], UINT16_MAX, &cmd) ||
                      cmd >= (1U << (8 * clen)))) {
        return INVALID;
    }
    if (argc == 5 && !*argv[1] && !*argv[2]) {
        clen = 0;
    }
    if (argc == 5 && (!number(argv[4], 4, &alen) || !number(argv[3], UINT32_MAX, &addr) ||
                      (alen < 4 && addr >= (1U << (8 * alen))))) {
        return INVALID;
    }
    if (!spi || (read && spi_pins[1] < 0)) {
        return IO_FAIL;
    }
    unsigned head = clen + alen;
    for (unsigned i = 0; i < clen; i++) {
        tx[(spi_order & 1) ? i : clen - 1 - i] = cmd >> (8 * i);
    }
    for (unsigned i = 0; i < alen; i++) {
        tx[(spi_order & 1) ? clen + i : head - 1 - i] = i < 4 ? addr >> (8 * i) : 0;
    }
    memset(tx + head, 0xff, len);
    if (!read && len && !receive(tx + head, len)) {
        return IO_FAIL;
    }
    if (spi_order & 1) {
        for (unsigned i = 0; i < head + len; i++) {
            tx[i] = reverse_byte(tx[i]);
        }
    }
    if (spi_pins[3] >= 0) {
        bflb_gpio_reset(gpio, spi_pins[3]);
    }
    int ret = 0;
    if (head + len) {
#ifdef CONFIG_ATMODULE_SPI_DMA
        if (use_dma) ret = at_spi_dma_exchange(spi, head + len);
        else
#endif
            ret = bflb_spi_poll_exchange(spi, tx, rx, head + len);
    }
    if (spi_pins[3] >= 0) {
        bflb_gpio_set(gpio, spi_pins[3]);
    }
    if (ret) {
        return IO_FAIL;
    }
    if (read) {
        if (spi_order & 2) {
            for (unsigned i = head; i < head + len; i++) {
                rx[i] = reverse_byte(rx[i]);
            }
        }
        if (!report_hex("+DRVSPIRD:", rx + head, len)) {
            return IO_FAIL;
        }
    }
    return AT_RESULT_CODE_OK;
}

static int spi_read(int argc, const char **argv) { return spi_transfer(argc, argv, true); }
static int spi_write(int argc, const char **argv) { return spi_transfer(argc, argv, false); }

static TimerHandle_t fade_timer;
static struct {
    uint16_t initial, target;
    uint32_t duration;
    uint64_t start;
} fades[4];

static void fade_tick(TimerHandle_t timer)
{
    uint64_t now = bflb_mtimer_get_time_us() / 1000;
    bool pending = false;
    taskENTER_CRITICAL();
    for (unsigned i = 0; i < pwm_count; i++) {
        if (!fades[i].duration) {
            continue;
        }
        uint64_t elapsed = now >= fades[i].start ? now - fades[i].start : 0;
        if (elapsed >= fades[i].duration) {
            pwm_duty[i] = fades[i].target;
            fades[i].duration = 0;
        } else {
            int delta = (int)fades[i].target - fades[i].initial;
            pwm_duty[i] = fades[i].initial + (int64_t)delta * (int64_t)elapsed / fades[i].duration;
            pending = true;
        }
        bflb_pwm_v2_channel_set_threshold(pwm, pwm_pins[i] % 4, 0, pwm_duty[i]);
    }
    if (!pending && timer == fade_timer) {
        (void)xTimerStop(timer, 0);
    }
    taskEXIT_CRITICAL();
}

static int pwm_init(int argc, const char **argv)
{
    uint32_t freq, bits, mask = 0;
    uint8_t pins[4];
    if (!number(argv[0], 8000000, &freq) || !freq || !number(argv[1], 15, &bits)) {
        return INVALID;
    }
    uint32_t clock = bflb_clk_get_system_clock(BFLB_SYSTEM_XCLK);
    uint16_t period = 1U << bits;
    uint64_t rate = (uint64_t)freq * period;
    uint32_t divisor = (clock + rate / 2) / rate;
    if (!divisor || divisor > UINT16_MAX || rate > clock) {
        return INVALID;
    }
    for (int i = 0; i < argc - 2; i++) {
        uint32_t pin;
        if (!number(argv[i + 2], GPIO_PIN_MAX - 1, &pin)) {
            return INVALID;
        }
        /* The BL616 board uses single-ended mode: GPIO n drives channel n % 4. */
        uint32_t ch = pin % 4;
        if (mask & (1U << ch)) {
            return INVALID;
        }
        bool owned = false;
        for (unsigned j = 0; j < pwm_count; j++) {
            owned |= pwm_pins[j] == pin;
        }
        if (!owned && !pin_free(pin)) {
            return IO_FAIL;
        }
        pins[i] = pin;
        mask |= 1U << ch;
    }
    struct bflb_device_s *dev = bflb_device_get_by_name("pwm_v2_0");
    if (!dev) {
        return UNAVAILABLE;
    }
    struct bflb_pwm_v2_config_s cfg = {
        .clk_source = BFLB_SYSTEM_XCLK,
        .clk_div = divisor, .period = period
    };
    struct bflb_pwm_v2_channel_config_s channel_cfg = { .positive_polarity = PWM_POLARITY_ACTIVE_HIGH };
    taskENTER_CRITICAL();
    memset(fades, 0, sizeof(fades));
    memset(pwm_duty, 0, sizeof(pwm_duty));
    unsigned previous_count = pwm_count;
    pwm_count = 0;
    taskEXIT_CRITICAL();
    if (pwm) {
        bflb_pwm_v2_stop(pwm);
        for (unsigned i = 0; i < previous_count; i++) {
            bflb_pwm_v2_channel_positive_stop(pwm, pwm_pins[i] % 4);
            bflb_gpio_deinit(gpio, pwm_pins[i]);
        }
    }
    pwm = dev;
    pwm_period = period;
    unsigned count = argc - 2;
    memcpy(pwm_pins, pins, count);
    bflb_pwm_v2_init(pwm, &cfg);
    for (unsigned i = 0; i < count; i++) {
        bflb_pwm_v2_channel_init(pwm, pwm_pins[i] % 4, &channel_cfg);
        bflb_pwm_v2_channel_set_threshold(pwm, pwm_pins[i] % 4, 0, 0);
        bflb_gpio_init(gpio, pwm_pins[i], GPIO_FUNC_PWM0 | ALT_FLAGS);
        bflb_pwm_v2_channel_positive_start(pwm, pwm_pins[i] % 4);
    }
    bflb_pwm_v2_start(pwm);
    taskENTER_CRITICAL();
    pwm_count = count;
    taskEXIT_CRITICAL();
    return AT_RESULT_CODE_OK;
}

static int pwm_set(int argc, const char **argv, bool fade)
{
    uint32_t target[4] = {0}, duration[4] = {0};
    unsigned stride = fade ? 2 : 1, mask = 0;
    if (fade && argc % stride && !*argv[argc - 1]) {
        argc--;
    }
    if (!pwm || argc % stride || argc > pwm_count * stride) {
        return INVALID;
    }
    for (unsigned i = 0; i < argc / stride; i++) {
        const char **args = argv + i * stride;
        if (!*args[0] && (!fade || !*args[1])) {
            continue;
        }
        if (!number(args[0], pwm_period - (fade ? 1 : 0), &target[i]) ||
            (fade && !number(args[1], INT32_MAX, &duration[i]))) {
            return INVALID;
        }
        mask |= 1U << i;
    }
    if (!mask) {
        return INVALID;
    }
    taskENTER_CRITICAL();
    if (fade && xTimerStart(fade_timer, 0) != pdPASS) {
        taskEXIT_CRITICAL();
        return IO_FAIL;
    }
    uint64_t now = bflb_mtimer_get_time_us() / 1000;
    for (unsigned i = 0; i < pwm_count; i++) {
        if (mask & (1U << i)) {
            fades[i].initial = pwm_duty[i];
            fades[i].target = target[i];
            fades[i].start = now;
            fades[i].duration = duration[i];
            if (!duration[i]) {
                pwm_duty[i] = target[i];
                bflb_pwm_v2_channel_set_threshold(pwm, pwm_pins[i] % 4, 0, pwm_duty[i]);
            }
        }
    }
    taskEXIT_CRITICAL();
    return AT_RESULT_CODE_OK;
}

static int pwm_set_duty(int argc, const char **argv) { return pwm_set(argc, argv, false); }
static int pwm_fade(int argc, const char **argv) { return pwm_set(argc, argv, true); }

static int adc_read(int argc, const char **argv)
{
    static const uint8_t pins[] = {20, 19, 2, 3, 14, 13, 12, 10};
    /* Nominal ESP32 ADC full-scale voltages at 0, 2.5, 6 and 12 dB. */
    static const uint16_t full_scale_mv[] = {1100, 1467, 2200, 3900};
    uint32_t channel, atten;
    if (!number(argv[0], 7, &channel) || !number(argv[1], 3, &atten)) return INVALID;
    if (!pin_free(pins[channel])) return IO_FAIL;
    struct bflb_device_s *adc = bflb_device_get_by_name("adc");
    if (!adc) return UNAVAILABLE;
    const uint32_t reference_mv = atten < 2 ? 2000 : 3200;
    struct bflb_adc_config_s cfg = { .clk_div = ADC_CLK_DIV_32, .resolution = ADC_RESOLUTION_16B,
                                     .vref = atten < 2 ? ADC_VREF_2P0V : ADC_VREF_3P2V };
    struct bflb_adc_channel_s input = { .pos_chan = channel, .neg_chan = ADC_CHANNEL_GND };
    int ret = IO_FAIL;
    bflb_gpio_init(gpio, pins[channel], GPIO_ANALOG | GPIO_SMT_EN | GPIO_DRV_0);
    bflb_adc_init(adc, &cfg);
    if (bflb_adc_channel_config(adc, &input, 1) == 0) {
        bflb_adc_start_conversion(adc);
        uint64_t start = bflb_mtimer_get_time_us();
        while (bflb_adc_get_count(adc) == 0 && bflb_mtimer_get_time_us() - start < 100000) {
        }
        if (bflb_adc_get_count(adc)) {
            struct bflb_adc_result_s sample;
            uint32_t raw = bflb_adc_read_raw(adc);
            bflb_adc_parse_result(adc, &raw, &sample, 1);
            if (sample.pos_chan == channel) {
                uint32_t divisor = 16U * full_scale_mv[atten];
                uint32_t code = ((uint32_t)sample.value * reference_mv + divisor / 2) / divisor;
                at_report_string("+DRVADC:%u", code < 4096 ? code : 4095);
                ret = AT_RESULT_CODE_OK;
            }
        }
        bflb_adc_stop_conversion(adc);
    }
    bflb_adc_deinit(adc);
    bflb_gpio_deinit(gpio, pins[channel]);
    return ret;
}

static const at_cmd_struct driver_commands[] = {
    {"+DRVADC", NULL, adc_read, NULL, 2, 2},
    {"+DRVI2CINIT", NULL, i2c_init, NULL, 1, 4},
    {"+DRVI2CRD", NULL, i2c_read, NULL, 3, 3},
    {"+DRVI2CWRDATA", NULL, i2c_write, NULL, 3, 3},
    {"+DRVI2CWRBYTES", NULL, i2c_bytes, NULL, 4, 4},
    {"+DRVSPICONFGPIO", NULL, spi_gpio, NULL, 4, 4},
    {"+DRVSPIINIT", NULL, spi_init, NULL, 1, 6},
    {"+DRVSPIRD", NULL, spi_read, NULL, 1, 5},
    {"+DRVSPIWR", NULL, spi_write, NULL, 1, 5},
    {"+DRVPWMINIT", NULL, pwm_init, NULL, 3, 6},
    {"+DRVPWMDUTY", NULL, pwm_set_duty, NULL, 1, 4},
    {"+DRVPWMFADE", NULL, pwm_fade, NULL, 2, 9},
    {NULL, NULL, NULL, NULL, 0, 0}
};

int at_driver_register(void)
{
    gpio = bflb_device_get_by_name("gpio");
    if (!gpio) {
        return -1;
    }
    TickType_t ticks = pdMS_TO_TICKS(10);
    fade_timer = xTimerCreate("at_pwm", ticks ? ticks : 1, pdTRUE, NULL, fade_tick);
    if (!fade_timer) {
        return -1;
    }
    if (at_cmd_register(driver_commands, sizeof(driver_commands) / sizeof(*driver_commands)) != 0) {
        xTimerDelete(fade_timer, portMAX_DELAY);
        fade_timer = NULL;
        return -1;
    }
    return 0;
}

void at_driver_deinit(void)
{
    const char *zero[] = {"0"};
    if (!fade_timer) {
        return;
    }
    taskENTER_CRITICAL();
    unsigned count = pwm_count;
    pwm_count = 0;
    taskEXIT_CRITICAL();
    xTimerDelete(fade_timer, portMAX_DELAY);
    fade_timer = NULL;
    if (pwm) {
        bflb_pwm_v2_deinit(pwm);
        for (unsigned i = 0; i < count; i++) {
            bflb_gpio_deinit(gpio, pwm_pins[i]);
        }
        pwm = NULL;
    }
    spi_init(1, zero);
    i2c_release(0);
    i2c_release(1);
    spi_configured = false;
}

/* SPDX-License-Identifier: Apache-2.0 */
#include "wave_player.h"
#include "audio_pcm.h"
#if defined(CONFIG_PVMP3DEC) && !defined(CONFIG_BSP_AUDIO_PCM)
#include "mp3_player.h"
#endif
#include "bflb_i2c.h"
#include "bflb_flash.h"
#include "bflb_mtimer.h"
#include "board.h"
#include "shell.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include "audio_pcm_transport.h"

int wave_player_init(const wave_player_hw_cfg_t *hw_cfg)
{
    return audio_pcm_engine_init(hw_cfg);
}

#ifndef CONFIG_WAVE_PLAYER_CODEC_REG_CLI
#define WAVE_PLAYER_CODEC_REG_CLI 1
#else
#define WAVE_PLAYER_CODEC_REG_CLI CONFIG_WAVE_PLAYER_CODEC_REG_CLI
#endif

#if WAVE_PLAYER_TEST_WAVE && !defined(CONFIG_BSP_AUDIO_PCM)
#include "incbin.h"
INCBIN(wave_src_buffer0, "../../bsp/common/audio_player/ruyuan_30s_16k_mono.wav");
INCBIN(wave_src_buffer1, "../../bsp/common/audio_player/therose_30s_11k.wav");
#endif

typedef struct {
    const uint8_t *src;
    size_t src_len;
    Ring_Buffer_Type *rb;
    SemaphoreHandle_t sem_wave_rb_space;
#if WAVE_PLAYER_ENABLE_REC
    bool restore_rec_enable;
    bool rec_enable_after_done;
#endif
} wave_src_task_cfg_t;

#if WAVE_PLAYER_TEST_WAVE && !defined(CONFIG_BSP_AUDIO_PCM)
static int wave_player_play_one_wave(const uint8_t *src, size_t src_len, uint32_t sample_rate_hz,
                                     uint8_t src_channels, bool restore_rec_enable, bool rec_enable_after_done);
#endif

#if WAVE_PLAYER_CODEC_REG_CLI && !defined(CONFIG_BSP_AUDIO_PCM)
static int wave_player_codec_i2c_write_reg8(struct bflb_device_s *i2c, uint8_t addr, uint8_t reg, uint8_t val)
{
    struct bflb_i2c_msg_s msgs[2];

    if (i2c == NULL) {
        return -1;
    }

    msgs[0].addr = addr;
    msgs[0].flags = I2C_M_NOSTOP;
    msgs[0].buffer = &reg;
    msgs[0].length = 1;

    msgs[1].addr = addr;
    msgs[1].flags = 0;
    msgs[1].buffer = &val;
    msgs[1].length = 1;

    return bflb_i2c_transfer(i2c, msgs, 2);
}

static int wave_player_codec_i2c_read_reg8(struct bflb_device_s *i2c, uint8_t addr, uint8_t reg, uint8_t *out_val)
{
    struct bflb_i2c_msg_s msgs[2];

    if (i2c == NULL || out_val == NULL) {
        return -1;
    }

    msgs[0].addr = addr;
    msgs[0].flags = I2C_M_NOSTOP;
    msgs[0].buffer = &reg;
    msgs[0].length = 1;

    msgs[1].addr = addr;
    msgs[1].flags = I2C_M_READ;
    msgs[1].buffer = out_val;
    msgs[1].length = 1;

    return bflb_i2c_transfer(i2c, msgs, 2);
}

static audio_codec_dev_t *wave_player_codec_cli_get_codec(bool capture)
{
    return capture ? &g_audio.cap_codec : &g_audio.play_codec;
}

static struct bflb_device_s *wave_player_codec_cli_get_builtin_dev(bool capture)
{
    return capture ? g_audio.auadc_dev : g_audio.audac_dev;
}

static const char *wave_player_codec_cli_role_name(bool capture)
{
    return capture ? "cap" : "play";
}

static int wave_player_codec_cli_parse_role(const char *arg, bool *capture)
{
    if (arg == NULL || capture == NULL) {
        return -1;
    }

    if (strcmp(arg, "play") == 0 || strcmp(arg, "playback") == 0 || strcmp(arg, "tx") == 0) {
        *capture = false;
        return 0;
    }

    if (strcmp(arg, "cap") == 0 || strcmp(arg, "capture") == 0 || strcmp(arg, "rec") == 0 || strcmp(arg, "rx") == 0) {
        *capture = true;
        return 0;
    }

    return -1;
}

static int wave_player_codec_cli_validate_width(uint8_t width)
{
    if (width == 8U || width == 16U || width == 32U) {
        return 0;
    }

    return -1;
}

static int wave_player_codec_cli_mmio_read(uint32_t addr, uint8_t width, uint32_t *value)
{
    if (value == NULL) {
        return -1;
    }

    if (wave_player_codec_cli_validate_width(width) != 0) {
        return -1;
    }

    if ((width == 16U && (addr & 0x1U) != 0U) || (width == 32U && (addr & 0x3U) != 0U)) {
        return -1;
    }

    if (width == 8U) {
        *value = (uint32_t)getreg8(addr);
    } else if (width == 16U) {
        *value = (uint32_t)getreg16(addr);
    } else {
        *value = getreg32(addr);
    }

    return 0;
}

static int wave_player_codec_cli_mmio_write(uint32_t addr, uint8_t width, uint32_t value)
{
    if (wave_player_codec_cli_validate_width(width) != 0) {
        return -1;
    }

    if ((width == 16U && (addr & 0x1U) != 0U) || (width == 32U && (addr & 0x3U) != 0U)) {
        return -1;
    }

    if (width == 8U) {
        putreg8((uint8_t)value, addr);
    } else if (width == 16U) {
        putreg16((uint16_t)value, addr);
    } else {
        putreg32(value, addr);
    }

    return 0;
}

static int wave_player_codec_cli_read_internal(bool capture, uint32_t reg, uint8_t width, uint32_t *value)
{
    audio_codec_dev_t *codec = wave_player_codec_cli_get_codec(capture);

    if (codec == NULL || codec->drv == NULL) {
        return -1;
    }

    if (codec->type == AUDIO_CODEC_TYPE_BL) {
        struct bflb_device_s *dev = wave_player_codec_cli_get_builtin_dev(capture);

        if (dev == NULL) {
            return -2;
        }

        return wave_player_codec_cli_mmio_read(dev->reg_base + reg, width, value);
    }

    if (width != 8U || reg > 0xFFU || codec->i2c == NULL || value == NULL) {
        return -1;
    }

    {
        uint8_t regv = 0U;
        int ret = wave_player_codec_i2c_read_reg8(codec->i2c, codec->i2c_addr, (uint8_t)reg, &regv);
        if (ret != 0) {
            return ret;
        }
        *value = regv;
    }

    return 0;
}

/* A register read also reconfigures the shared I2C controller. */
static int wave_player_codec_cli_read(bool capture, uint32_t reg, uint8_t width, uint32_t *value)
{
    return wave_player_codec_cli_read_internal(capture, reg, width, value);
}

static int wave_player_codec_cli_write_internal(bool capture, uint32_t reg, uint32_t value, uint8_t width)
{
    audio_codec_dev_t *codec = wave_player_codec_cli_get_codec(capture);

    if (codec == NULL || codec->drv == NULL) {
        return -1;
    }

    if (codec->type == AUDIO_CODEC_TYPE_BL) {
        struct bflb_device_s *dev = wave_player_codec_cli_get_builtin_dev(capture);

        if (dev == NULL) {
            return -2;
        }

        return wave_player_codec_cli_mmio_write(dev->reg_base + reg, width, value);
    }

    if (width != 8U || reg > 0xFFU || value > 0xFFU || codec->i2c == NULL) {
        return -1;
    }

    return wave_player_codec_i2c_write_reg8(codec->i2c, codec->i2c_addr, (uint8_t)reg, (uint8_t)value);
}

static int wave_player_codec_cli_write(bool capture, uint32_t reg, uint32_t value, uint8_t width)
{
    return wave_player_codec_cli_write_internal(capture, reg, value, width);
}

static void wave_player_codec_cli_usage(void)
{
    printf("usage: codec_reg r <play|cap> <reg> [width]\r\n");
    printf("       codec_reg w <play|cap> <reg> <value> [width]\r\n");
    printf("note: ext codec width fixed to 8; builtin codec width supports 8/16/32 and defaults to 32\r\n");
}
#endif

#if !defined(CONFIG_BSP_AUDIO_PCM)
void wave_player_config(uint32_t samplerate_hz, uint32_t tx_block_bytes, uint32_t rx_block_bytes, uint8_t channels)
{
    (void)wave_player_config_internal(samplerate_hz, tx_block_bytes, rx_block_bytes, channels);
}
#endif

#if WAVE_PLAYER_ENABLE_REC
#if WAVE_PLAYER_ENABLE_REC_RB
#if !defined(CONFIG_BSP_AUDIO_PCM)
#define WAVE_PLAYER_REC_DUMP_FLASH_ADDR_DEFAULT       (0x378000U)
#define WAVE_PLAYER_REC_DUMP_FLASH_MEDIA_SIZE_DEFAULT (0x71000U)
#define WAVE_PLAYER_REC_DUMP_FLASH_ERASE_ALIGN        (4096U)

static uint32_t align_up_u32(uint32_t value, uint32_t align)
{
    if (align == 0U) {
        return value;
    }

    uint32_t rem = value % align;
    if (rem == 0U) {
        return value;
    }

    return value + (align - rem);
}

/* Preserve the legacy mono export API without mixing the stored slots. */
static int16_t recorder_mono_sample(uint32_t frame)
{
    int32_t sum = 0;
    uint32_t selected = 0U;
    for (uint32_t c = 0U; c < g_audio.rec_channels; c++) {
        if (g_audio.capture_layout.mic_mask & (1U << c)) {
            sum += g_rec_pcm[frame * g_audio.rec_channels + c];
            selected++;
        }
    }
    return selected > 0U ? (int16_t)(sum / (int32_t)selected) : 0;
}

static int wave_player_rec_dump_flash_internal(uint32_t flash_addr, uint32_t max_bytes)
{
    uint32_t write_pos;
    uint32_t sample_rate;
    uint32_t total_samples;
    uint32_t capacity;
    uint32_t start_idx;
    uint32_t erase_bytes;
    uint32_t dump_bytes;
    bool filled;
    bool truncated = false;

    if (g_audio.wave_task != NULL) {
        printf("rec_dump_flash: audio active, stop playback/record first\r\n");
        return -1;
    }

    taskENTER_CRITICAL();
    write_pos = g_audio.rec_write;
    filled = g_audio.rec_filled;
    capacity = g_audio.rec_capacity;
    sample_rate = g_audio.rec_sample_rate_hz;
    taskEXIT_CRITICAL();

    total_samples = filled ? capacity : write_pos;
    if (total_samples == 0U || g_audio.capture_layout.mic_mask == 0U) {
        printf("rec_dump_flash: no data\r\n");
        return -1;
    }

    start_idx = filled ? (write_pos % capacity) : 0U;

    max_bytes &= ~(uint32_t)(sizeof(int16_t) - 1U);
    if (max_bytes == 0U) {
        printf("rec_dump_flash: max_bytes must be >= %u\r\n", (unsigned)sizeof(int16_t));
        return -1;
    }

    if ((total_samples * (uint32_t)sizeof(int16_t)) > max_bytes) {
        uint32_t limit_samples = max_bytes / (uint32_t)sizeof(int16_t);
        uint32_t skip_samples = total_samples - limit_samples;
        start_idx = (start_idx + skip_samples) % capacity;
        total_samples = limit_samples;
        truncated = true;
    }

    dump_bytes = total_samples * (uint32_t)sizeof(int16_t);
    erase_bytes = align_up_u32(dump_bytes, WAVE_PLAYER_REC_DUMP_FLASH_ERASE_ALIGN);
    if (erase_bytes < dump_bytes) {
        printf("rec_dump_flash: erase size overflow\r\n");
        return -1;
    }

    if ((flash_addr + erase_bytes) < flash_addr) {
        printf("rec_dump_flash: address overflow\r\n");
        return -1;
    }

    if (sample_rate == 0U) {
        sample_rate = 16000U;
    }

    if (bflb_flash_erase(flash_addr, erase_bytes) != 0) {
        printf("rec_dump_flash: erase failed addr=0x%08lx len=0x%08lx\r\n", (unsigned long)flash_addr,
               (unsigned long)erase_bytes);
        return -1;
    }

    int16_t pcm[64];
    for (uint32_t offset = 0U; offset < total_samples;) {
        uint32_t count = total_samples - offset;
        if (count > sizeof(pcm) / sizeof(pcm[0])) {
            count = sizeof(pcm) / sizeof(pcm[0]);
        }
        for (uint32_t i = 0U; i < count; i++) {
            pcm[i] = recorder_mono_sample((start_idx + offset + i) % capacity);
        }
        uint32_t addr = flash_addr + offset * sizeof(int16_t);
        uint32_t bytes = count * sizeof(int16_t);
        if (bflb_flash_write(addr, (uint8_t *)pcm, bytes) != 0) {
            printf("rec_dump_flash: write failed addr=0x%08lx len=0x%08lx\r\n", (unsigned long)addr,
                   (unsigned long)bytes);
            return -1;
        }
        offset += count;
    }

    printf("rec_dump_flash: addr=0x%08lx bytes=%lu samples=%lu sample_rate=%lu ch=1 erase=0x%08lx%s\r\n",
           (unsigned long)flash_addr, (unsigned long)dump_bytes, (unsigned long)total_samples,
           (unsigned long)sample_rate, (unsigned long)erase_bytes, truncated ? " [truncated to media window]" : "");
    return 0;
}

static int wave_player_rec_dump_flash(uint32_t flash_addr, uint32_t max_bytes)
{
    return wave_player_rec_dump_flash_internal(flash_addr, max_bytes);
}
#endif
#endif

#endif

uint32_t wave_player_feed_blocking(uint8_t *data, uint32_t len)
{
    if (data == NULL || len == 0) {
        return 0;
    }

    uint32_t wrote_total = 0;
    while (wrote_total < len) {
        if (g_audio.paused || g_audio.stop || g_audio.wave_task == NULL) {
            break;
        }
        uint32_t empty = Ring_Buffer_Get_Empty_Length(&g_audio.wave_rb);
        if (empty == 0) {
            if (g_audio.sem_wave_rb_space != NULL) {
                (void)xSemaphoreTake(g_audio.sem_wave_rb_space, portMAX_DELAY);
            } else {
                vTaskDelay(pdMS_TO_TICKS(1));
            }
            continue;
        }

        uint32_t remain = len - wrote_total;
        uint32_t chunk = (remain < empty) ? remain : empty;
        uint32_t wrote = Ring_Buffer_Write(&g_audio.wave_rb, data + wrote_total, chunk);
        WAVE_PLAYER_DIAG_NOTE_TX_SOURCE_WRITE(wrote);
        wrote_total += wrote;
        if (wrote < chunk) {
            if (g_audio.paused || g_audio.stop) {
                break;
            }
            if (g_audio.sem_wave_rb_space != NULL) {
                (void)xSemaphoreTake(g_audio.sem_wave_rb_space, portMAX_DELAY);
            } else {
                vTaskDelay(pdMS_TO_TICKS(1));
            }
        }
    }

    return wrote_total;
}
int wave_player_start(void)
{
    if (!g_audio.io_started) {
        if (g_audio.logical_tx_block_bytes == 0U) {
            printf("wave_player: configure before start\r\n");
            return -EINVAL;
        }
        int result = wave_player_config_internal(g_audio.src_hz, g_audio.logical_tx_block_bytes,
                                                  g_audio.rx_block_bytes, g_audio.src_channels);
        if (result != 0) {
            return result;
        }
    }
    return audio_pcm_start_task();
}

#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_start_buffered(void)
{
    if (g_audio.wave_task != NULL) {
        return -EBUSY;
    }
    g_audio.startup_buffered = true;
    int result = wave_player_start();
    if (result) {
        g_audio.startup_buffered = false;
    }
    return result;
}
#endif

typedef struct {
    void (*run)(void *);
    void *arg;
} wave_player_source_cfg_t;

#if !defined(CONFIG_BSP_AUDIO_PCM)
static void wave_player_source_task(void *arg)
{
    wave_player_source_cfg_t cfg = *(wave_player_source_cfg_t *)arg;
    vPortFree(arg);
    cfg.run(cfg.arg);
    taskENTER_CRITICAL();
    g_audio.wave_src_task = NULL;
    taskEXIT_CRITICAL();
    vTaskDelete(NULL);
}

int wave_player_start_source_task(void (*run)(void *), void *arg)
{
    if (run == NULL) {
        return -EINVAL;
    }
    int result = -EBUSY;
    if (g_audio.wave_src_task == NULL && wave_player_is_running()) {
        wave_player_source_cfg_t *cfg = pvPortMalloc(sizeof(*cfg));
        if (cfg == NULL) {
            result = -ENOMEM;
        } else {
            cfg->run = run;
            cfg->arg = arg;
            if (xTaskCreate(wave_player_source_task, (char *)"wave_src", 384,
                            cfg, 2, &g_audio.wave_src_task) == pdPASS) {
                result = 0;
            } else {
                vPortFree(cfg);
                result = -ENOMEM;
            }
        }
    }
    return result;
}
#endif

#if !defined(CONFIG_BSP_AUDIO_PCM)
void wave_player_drain(void)
{
    if (!wave_player_is_running()) {
        return;
    }
    uint32_t epoch = audio_pcm_engine_begin_drain();
    while (audio_pcm_engine_drain_status(epoch) == -EAGAIN) {
        vTaskDelay(1);
    }
}
#endif

/* Start audio suspend */
#if !defined(CONFIG_BSP_AUDIO_PCM)
static int wave_player_suspend_internal(void)
{
    if (g_audio.wave_task == NULL) {
        return 0;
    }
    audio_io_pause();
    g_audio.paused = true;
    xSemaphoreGive(g_audio.sem_wave_rb_space);

    return 0;
}

int wave_player_suspend(void)
{
    return wave_player_suspend_internal();
}

static int wave_player_resume_internal(void)
{
    if (g_audio.wave_task == NULL || !g_audio.paused) {
        return 0;
    }
    if (g_audio.startup_buffered && !g_audio.playback_primed) {
        g_audio.paused = false;
        return 0;
    }
    int result = audio_io_resume(true);
    if (result == 0) {
        g_audio.paused = false;
    }
    return result;
}

int wave_player_resume(void)
{
    return wave_player_resume_internal();
}
#endif

#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_stop(void)
{
    int result = audio_pcm_stop_task(UINT32_MAX);
    /* Let the old source finish cleanup before another playback starts. */
    if (result == 0 && g_audio.wave_src_task != xTaskGetCurrentTaskHandle()) {
        while (g_audio.wave_src_task != NULL) {
            vTaskDelay(1);
        }
    }
    return result;
}
#endif

#if WAVE_PLAYER_ENABLE_REC && !defined(CONFIG_BSP_AUDIO_PCM)
static int wave_player_rec_set_callback_internal(wave_player_rec_cb_t cb, void *user_data)
{
    taskENTER_CRITICAL();
    g_audio.rec_cb = cb;
    g_audio.rec_cb_user_data = user_data;
    taskEXIT_CRITICAL();
    return 0;
}

int wave_player_rec_set_callback(wave_player_rec_cb_t cb, void *user_data)
{
    return wave_player_rec_set_callback_internal(cb, user_data);
}

int wave_player_rec_set_stop_callback(wave_player_rec_stop_cb_t cb, void *user_data)
{
    taskENTER_CRITICAL();
    g_audio.rec_stop_cb = cb;
    g_audio.rec_stop_cb_user_data = user_data;
    taskEXIT_CRITICAL();
    return 0;
}

static int wave_record_enable_internal(bool enable)
{
    if (g_audio.io_started) {
        printf("rec_en: playback active, stop playback first\r\n");
        return -EBUSY;
    }

    g_audio.rec_enable = enable;

    return 0;
}

int wave_record_enable(bool enable)
{
    return wave_record_enable_internal(enable);
}

bool wave_record_is_enabled(void)
{
    return g_audio.rec_enable;
}

int wave_player_rec_get_mono(int16_t *dst, uint32_t max_samples, uint32_t *out_samples)
{
#if WAVE_PLAYER_ENABLE_REC_RB
    if (out_samples != NULL) {
        *out_samples = 0U;
    }
    if (dst == NULL || out_samples == NULL || max_samples == 0U) {
        return -1;
    }

    taskENTER_CRITICAL();
    uint32_t write_pos = g_audio.rec_write;
    bool filled = g_audio.rec_filled;
    uint32_t capacity = g_audio.rec_capacity;
    uint32_t total = filled ? capacity : write_pos;
    if (total == 0U || g_audio.capture_layout.mic_mask == 0U) {
        taskEXIT_CRITICAL();
        return 0;
    }
    if (total > max_samples) {
        total = max_samples;
    }

    uint32_t start = filled ? (write_pos + capacity - total) % capacity : 0U;
    for (uint32_t i = 0U; i < total; i++) {
        dst[i] = recorder_mono_sample((start + i) % capacity);
    }
    taskEXIT_CRITICAL();

    *out_samples = total;
    return 0;
#else
    (void)dst;
    (void)max_samples;
    if (out_samples != NULL) {
        *out_samples = 0U;
    }
    return -1;
#endif
}

static int wave_player_rec_start_internal(uint32_t duration_ms, uint32_t sample_rate_hz, uint8_t channels)
{
    if (duration_ms == 0 || sample_rate_hz == 0 || channels == 0) {
        return -1;
    }

    /* Allow DMA startup and the final partial capture period while still
     * returning promptly if capture never starts. */
    uint64_t timeout_ticks = ((uint64_t)duration_ms + 500U) * configTICK_RATE_HZ / 1000U;
    if (timeout_ticks >= portMAX_DELAY) {
        return -EINVAL;
    }

    bool prev_enable = wave_record_is_enabled();
    int ret = wave_record_enable(true);
    if (ret != 0) {
        return ret;
    }
#if WAVE_PLAYER_ENABLE_REC_RB
    taskENTER_CRITICAL();
    g_audio.rec_write = 0;
    g_audio.rec_filled = false;
    taskEXIT_CRITICAL();
#endif
    g_audio.rec_stop = false;
    g_audio.rec_duration_ms = duration_ms;
    g_audio.rec_received_samples = 0;
    g_audio.rec_discontinuous = false;

    uint32_t tx_block_bytes = WAVE_PLAYER_OUT_SAMPLES * WAVE_PLAYER_OUT_CHANNELS * sizeof(int16_t);
    int result = wave_player_config_internal(sample_rate_hz, tx_block_bytes, tx_block_bytes, channels);
    if (result == 0) {
        result = wave_player_start();
    }
    if (result == 0) {
        const TickType_t tick_start = xTaskGetTickCount();
        while (!g_audio.rec_stop && (xTaskGetTickCount() - tick_start) < (TickType_t)timeout_ticks) {
            vTaskDelay(1);
        }
        result = wave_player_stop();
        if (result == 0) {
            if (g_audio.rec_discontinuous) {
                printf("rec_start: capture discontinuity\r\n");
                result = -EIO;
            } else if (!g_audio.rec_stop) {
                printf("rec_start: capture timeout\r\n");
                result = -ETIMEDOUT;
            }
        }
    }
    g_audio.rec_duration_ms = 0;
    g_audio.rec_stop = false;
    (void)wave_record_enable(prev_enable);
    return result;
}

int wave_player_rec_start(uint32_t duration_ms, uint32_t sample_rate_hz, uint8_t channels)
{
    return wave_player_rec_start_internal(duration_ms, sample_rate_hz, channels);
}

static int wave_player_rec_stop_internal(void)
{
    if (!g_audio.rec_enable) {
        return 0;
    }

    g_audio.rec_stop = true;
    return 0;
}

int wave_player_rec_stop(void)
{
    return wave_player_rec_stop_internal();
}

static int cmd_rec_start(int argc, char **argv)
{
    if (argc != 2) {
        printf("usage: rec_start <duration_ms>\r\n");
        return -1;
    }
    char *end;
    uint32_t duration_ms = (uint32_t)strtoul(argv[1], &end, 10);
    if (end == argv[1] || *end != '\0' || duration_ms == 0U) {
        return -1;
    }

    int ret = wave_player_stop();
#if defined(CONFIG_PVMP3DEC) && !defined(CONFIG_BSP_AUDIO_PCM)
    if (ret == 0) {
        ret = mp3_player_stop();
    }
#endif
    if (ret != 0) {
        return ret;
    }
    uint32_t sample_rate = WAVE_PLAYER_FIX_SAMPLE_RATE > 0U ? WAVE_PLAYER_FIX_SAMPLE_RATE : WAVE_PLAYER_REC_MAX_FS_HZ;
    return wave_player_rec_start(duration_ms, sample_rate, WAVE_PLAYER_OUT_CHANNELS);
}

#if WAVE_PLAYER_ENABLE_REC_RB
typedef struct {
    uint8_t slot;
    bool rec_enable_after_done;
} rec_slot_play_cfg_t;

static void rec_slot_playback(void *arg)
{
    rec_slot_play_cfg_t *cfg = (rec_slot_play_cfg_t *)arg;
    uint32_t frames = g_audio.rec_filled ? g_audio.rec_capacity : g_audio.rec_write;
    uint32_t start = g_audio.rec_filled ? g_audio.rec_write : 0U;
    uint32_t offset = 0U;
    int16_t pcm[64];
    while (offset < frames && g_audio.wave_task != NULL && !g_audio.stop) {
        uint32_t count = frames - offset;
        if (count > sizeof(pcm) / sizeof(pcm[0])) {
            count = sizeof(pcm) / sizeof(pcm[0]);
        }
        for (uint32_t i = 0U; i < count; i++) {
            uint32_t frame = (start + offset + i) % g_audio.rec_capacity;
            pcm[i] = g_rec_pcm[frame * g_audio.rec_channels + cfg->slot];
        }
        uint32_t bytes = count * sizeof(int16_t);
        uint32_t sent = 0U;
        while (sent < bytes && wave_player_is_running()) {
            sent += wave_player_feed_blocking((uint8_t *)pcm + sent, bytes - sent);
            if (sent < bytes) {
                vTaskDelay(1);
            }
        }
        if (sent != bytes) {
            break;
        }
        offset += count;
    }
    if (offset == frames) {
        wave_player_drain();
    }
    bool rec_enable_after_done = cfg->rec_enable_after_done;
    vPortFree(cfg);
    wave_player_stop();
    wave_record_enable(rec_enable_after_done);
    taskENTER_CRITICAL();
    g_audio.wave_src_task = NULL;
    taskEXIT_CRITICAL();
    vTaskDelete(NULL);
}
#endif

static int cmd_rec_play_internal(int argc, char **argv)
{
#if !WAVE_PLAYER_ENABLE_REC_RB
    (void)argc;
    (void)argv;
    printf("rec_play: disabled (WAVE_PLAYER_ENABLE_REC_RB=0)\r\n");
    return -1;
#else
    if (argc != 2 || strncmp(argv[1], "slot", 4) != 0) {
        printf("usage: rec_play slot<N>\r\n");
        return -1;
    }
    char *end;
    unsigned long slot = strtoul(argv[1] + 4, &end, 10);
    if (end == argv[1] + 4 || *end != '\0') {
        return -1;
    }

    int ret = wave_player_stop();
#if defined(CONFIG_PVMP3DEC) && !defined(CONFIG_BSP_AUDIO_PCM)
    if (ret == 0) {
        ret = mp3_player_stop();
    }
#endif
    if (ret != 0) {
        return ret;
    }
    uint32_t frames = g_audio.rec_filled ? g_audio.rec_capacity : g_audio.rec_write;
    if (frames == 0U) {
        printf("rec_play: no data\r\n");
        return -1;
    }
    if (slot >= g_audio.rec_channels) {
        printf("rec_play: recorded slots: slot0-slot%u\r\n", (unsigned)(g_audio.rec_channels - 1U));
        return -1;
    }

    rec_slot_play_cfg_t *cfg = (rec_slot_play_cfg_t *)pvPortMalloc(sizeof(*cfg));
    if (cfg == NULL) {
        return -1;
    }
    bool prev_rec_enable = wave_record_is_enabled();
    wave_record_enable(false);
    uint32_t tx_bytes = WAVE_PLAYER_OUT_SAMPLES * WAVE_PLAYER_OUT_CHANNELS * sizeof(int16_t);
    ret = wave_player_config_internal(g_audio.rec_sample_rate_hz, tx_bytes, 0U, 1U);
    if (ret == 0) {
        ret = wave_player_start_buffered();
    }
    if (ret != 0) {
        vPortFree(cfg);
        wave_record_enable(prev_rec_enable);
        return ret;
    }
    *cfg = (rec_slot_play_cfg_t){
        .slot = (uint8_t)slot,
        .rec_enable_after_done = prev_rec_enable,
    };
    printf("rec_play: slot%lu, %lu frames, %lu Hz\r\n", slot, (unsigned long)frames,
           (unsigned long)g_audio.rec_sample_rate_hz);
    if (xTaskCreate(rec_slot_playback, (char *)"rec_play", 152, cfg, 2, &g_audio.wave_src_task) != pdPASS) {
        vPortFree(cfg);
        wave_player_stop();
        wave_record_enable(prev_rec_enable);
        return -1;
    }
    return 0;
#endif
}

static int cmd_rec_play(int argc, char **argv)
{
    return cmd_rec_play_internal(argc, argv);
}

static int cmd_rec_dump_flash(int argc, char **argv)
{
#if !WAVE_PLAYER_ENABLE_REC_RB
    (void)argc;
    (void)argv;
    printf("rec_dump_flash: disabled (WAVE_PLAYER_ENABLE_REC_RB=0)\r\n");
    return -1;
#else
    uint32_t flash_addr = WAVE_PLAYER_REC_DUMP_FLASH_ADDR_DEFAULT;
    uint32_t max_bytes = WAVE_PLAYER_REC_DUMP_FLASH_MEDIA_SIZE_DEFAULT;

    if (argc >= 2) {
        flash_addr = (uint32_t)strtoul(argv[1], NULL, 0);
    }
    if (argc >= 3) {
        max_bytes = (uint32_t)strtoul(argv[2], NULL, 0);
    }
    if (argc > 3) {
        printf("usage: rec_dump_flash [flash_addr] [max_bytes]\r\n");
        printf("default: rec_dump_flash 0x%08lx 0x%08lx\r\n",
               (unsigned long)WAVE_PLAYER_REC_DUMP_FLASH_ADDR_DEFAULT,
               (unsigned long)WAVE_PLAYER_REC_DUMP_FLASH_MEDIA_SIZE_DEFAULT);
        return -1;
    }

    return wave_player_rec_dump_flash(flash_addr, max_bytes);
#endif
}
#endif

#if !defined(CONFIG_BSP_AUDIO_PCM)
static int cmd_audio_start(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return wave_player_start();
}

static int cmd_audio_stop(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    int ret = wave_player_stop();
#if defined(CONFIG_PVMP3DEC) && !defined(CONFIG_BSP_AUDIO_PCM)
    if (ret == 0) {
        ret = mp3_player_stop();
    }
#endif
    return ret;
}
#endif

#if WAVE_PLAYER_CODEC_REG_CLI && !defined(CONFIG_BSP_AUDIO_PCM)
static int cmd_codec_reg(int argc, char **argv)
{
    bool capture = false;
    bool is_write = false;
    audio_codec_dev_t *codec;
    uint32_t reg;
    uint32_t value = 0U;
    uint8_t width;
    int ret;

    if (argc < 4) {
        wave_player_codec_cli_usage();
        return 0;
    }

    if (strcmp(argv[1], "r") == 0 || strcmp(argv[1], "read") == 0) {
        is_write = false;
    } else if (strcmp(argv[1], "w") == 0 || strcmp(argv[1], "write") == 0) {
        is_write = true;
    } else {
        wave_player_codec_cli_usage();
        return -1;
    }

    if (wave_player_codec_cli_parse_role(argv[2], &capture) != 0) {
        wave_player_codec_cli_usage();
        return -1;
    }

    codec = wave_player_codec_cli_get_codec(capture);
    if (codec == NULL || codec->drv == NULL) {
        printf("codec_reg: %s codec not initialized\r\n", wave_player_codec_cli_role_name(capture));
        return -1;
    }

    reg = (uint32_t)strtoul(argv[3], NULL, 0);
    width = (codec->type == AUDIO_CODEC_TYPE_BL) ? 32U : 8U;

    if (is_write) {
        if (argc < 5 || argc > 6) {
            wave_player_codec_cli_usage();
            return -1;
        }
        value = (uint32_t)strtoul(argv[4], NULL, 0);
        if (argc == 6) {
            width = (uint8_t)strtoul(argv[5], NULL, 0);
        }
        ret = wave_player_codec_cli_write(capture, reg, value, width);
        if (ret != 0) {
            printf("codec_reg: write failed, role=%s codec=%s type=%u reg=0x%lx width=%u ret=%d\r\n",
                   wave_player_codec_cli_role_name(capture), codec->name != NULL ? codec->name : "unknown",
                   (unsigned)codec->type, (unsigned long)reg, (unsigned)width, ret);
            return ret;
        }
        printf("codec_reg: write ok, role=%s codec=%s type=%u reg=0x%lx val=0x%lx width=%u\r\n",
               wave_player_codec_cli_role_name(capture), codec->name != NULL ? codec->name : "unknown",
               (unsigned)codec->type, (unsigned long)reg, (unsigned long)value, (unsigned)width);
        return 0;
    }

    if (argc > 5) {
        wave_player_codec_cli_usage();
        return -1;
    }
    if (argc == 5) {
        width = (uint8_t)strtoul(argv[4], NULL, 0);
    }

    ret = wave_player_codec_cli_read(capture, reg, width, &value);
    if (ret != 0) {
        printf("codec_reg: read failed, role=%s codec=%s type=%u reg=0x%lx width=%u ret=%d\r\n",
               wave_player_codec_cli_role_name(capture), codec->name != NULL ? codec->name : "unknown",
               (unsigned)codec->type, (unsigned long)reg, (unsigned)width, ret);
        return ret;
    }

    if (codec->type == AUDIO_CODEC_TYPE_BL) {
        struct bflb_device_s *dev = wave_player_codec_cli_get_builtin_dev(capture);
        printf("codec_reg: role=%s codec=%s base=0x%08lx reg=0x%lx addr=0x%08lx width=%u val=0x%lx\r\n",
               wave_player_codec_cli_role_name(capture), codec->name != NULL ? codec->name : "unknown",
               (unsigned long)((dev != NULL) ? dev->reg_base : 0U), (unsigned long)reg,
               (unsigned long)(((dev != NULL) ? dev->reg_base : 0U) + reg), (unsigned)width, (unsigned long)value);
    } else {
        printf("codec_reg: role=%s codec=%s i2c=0x%02x reg=0x%02lx val=0x%02lx\r\n",
               wave_player_codec_cli_role_name(capture), codec->name != NULL ? codec->name : "unknown",
               (unsigned)codec->i2c_addr, (unsigned long)reg, (unsigned long)value);
    }

    return 0;
}
#endif

#if WAVE_PLAYER_ENABLE_REC
#if !defined(CONFIG_BSP_AUDIO_PCM)
static int cmd_rec_en(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: rec_en <0|1>\r\n");
        printf("current rec_enable: %u\r\n", wave_record_is_enabled() ? 1U : 0U);
        return 0;
    }

    unsigned long en = strtoul(argv[1], NULL, 0);
    int ret = wave_record_enable(en != 0U);
    if (ret == 0) {
        printf("rec_enable=%u\r\n", wave_record_is_enabled() ? 1U : 0U);
    }
    return ret;
}
#endif

#endif

#if WAVE_PLAYER_TEST_WAVE && !defined(CONFIG_BSP_AUDIO_PCM)
static void wave_src_sink(void *arg)
{
    wave_src_task_cfg_t *cfg = (wave_src_task_cfg_t *)arg;
    if (cfg == NULL || cfg->src == NULL || cfg->src_len == 0 || cfg->rb == NULL) {
        printf("wave_src_sink: bad cfg\r\n");
        if (cfg != NULL) {
            vPortFree(cfg);
        }
        vTaskDelete(NULL);
    }

    size_t off = 0;
    while (off < cfg->src_len) {
        if (g_audio.stop || g_audio.wave_task == NULL) {
            break;
        }
        uint32_t empty = Ring_Buffer_Get_Empty_Length(cfg->rb);
        if (empty == 0) {
            if (cfg->sem_wave_rb_space != NULL) {
                (void)xSemaphoreTake(cfg->sem_wave_rb_space, portMAX_DELAY);
            } else {
                taskYIELD();
            }
            continue;
        }

        uint32_t chunk = empty;
        if (chunk > 512) {
            chunk = 512;
        }
        size_t remain = cfg->src_len - off;
        if (chunk > (uint32_t)remain) {
            chunk = (uint32_t)remain;
        }

        uint32_t wrote = Ring_Buffer_Write(cfg->rb, cfg->src + off, chunk);
        WAVE_PLAYER_DIAG_NOTE_TX_SOURCE_WRITE(wrote);
        off += wrote;
        if (wrote == 0) {
            if (cfg->sem_wave_rb_space != NULL) {
                (void)xSemaphoreTake(cfg->sem_wave_rb_space, portMAX_DELAY);
            } else {
                taskYIELD();
            }
        }
    }
    if (off == cfg->src_len) {
        wave_player_drain();
    }
    printf("wave_src_sink: done feeding\r\n");
    bool restore_rec_enable = false;
    bool rec_enable_after_done = false;
#if WAVE_PLAYER_ENABLE_REC
    restore_rec_enable = cfg->restore_rec_enable;
    rec_enable_after_done = cfg->rec_enable_after_done;
#endif
    vPortFree(cfg);
    wave_player_stop();
#if WAVE_PLAYER_ENABLE_REC
    if (restore_rec_enable) {
        wave_record_enable(rec_enable_after_done);
    }
#endif
    taskENTER_CRITICAL();
    g_audio.wave_src_task = NULL;
    taskEXIT_CRITICAL();
    vTaskDelete(NULL);
}
#endif

#if WAVE_PLAYER_TEST_WAVE && !defined(CONFIG_BSP_AUDIO_PCM)
static int wave_player_play_one_wave(const uint8_t *src, size_t src_len, uint32_t sample_rate_hz, uint8_t src_channels,
                                     bool restore_rec_enable, bool rec_enable_after_done)
{
    if (src == NULL || src_len == 0) {
        printf("play_one_wave: empty src\r\n");
        return -1;
    }

    uint32_t tx_block_bytes = WAVE_PLAYER_OUT_SAMPLES * WAVE_PLAYER_OUT_CHANNELS * sizeof(int16_t);
    wave_player_config(sample_rate_hz, tx_block_bytes, tx_block_bytes, src_channels);
    if (wave_player_start_buffered() != 0) {
#if WAVE_PLAYER_ENABLE_REC
        if (restore_rec_enable) {
            wave_record_enable(rec_enable_after_done);
        }
#endif
        return -1;
    }

    wave_src_task_cfg_t *src_cfg = (wave_src_task_cfg_t *)pvPortMalloc(sizeof(*src_cfg));
    if (src_cfg == NULL) {
        printf("play_one_wave: no mem for src_cfg\r\n");
        wave_player_stop();
#if WAVE_PLAYER_ENABLE_REC
        if (restore_rec_enable) {
            wave_record_enable(rec_enable_after_done);
        }
#endif
        return -1;
    }
    *src_cfg = (wave_src_task_cfg_t){
        .src = src,
        .src_len = src_len,
        .rb = &g_audio.wave_rb,
        .sem_wave_rb_space = g_audio.sem_wave_rb_space,
#if WAVE_PLAYER_ENABLE_REC
        .restore_rec_enable = restore_rec_enable,
        .rec_enable_after_done = rec_enable_after_done,
#endif
    };
    if (xTaskCreate(wave_src_sink, (char *)"wave_src", 144, src_cfg, 2, &g_audio.wave_src_task) != pdPASS) {
        printf("play_one_wave: create src task failed\r\n");
        vPortFree(src_cfg);
        wave_player_stop();
#if WAVE_PLAYER_ENABLE_REC
        if (restore_rec_enable) {
            wave_record_enable(rec_enable_after_done);
        }
#endif
        return -1;
    }
    return 0;
}
#endif

#if WAVE_PLAYER_TEST_WAVE && !defined(CONFIG_BSP_AUDIO_PCM)
static uint16_t wav_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | (uint16_t)(p[1] << 8);
}

static uint32_t wav_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int wave_player_play_wave_buffer_internal(const uint8_t *buf, size_t len)
{
    if (buf == NULL || len < 12) {
        printf("play_wave: invalid buffer\r\n");
        return -1;
    }

    if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
        printf("play_wave: invalid header\r\n");
        return -1;
    }

    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    uint16_t bits_per_sample = 0;
    const uint8_t *data = NULL;
    uint32_t data_size = 0;

    size_t off = 12;
    while (off + 8 <= len) {
        const uint8_t *chunk_id = buf + off;
        uint32_t chunk_size = wav_le32(buf + off + 4);
        off += 8;
        if (off + chunk_size > len) {
            break;
        }

        if (memcmp(chunk_id, "fmt ", 4) == 0) {
            if (chunk_size < 16) {
                printf("play_wave: fmt chunk too small\r\n");
                return -1;
            }
            uint16_t audio_format = wav_le16(buf + off + 0);
            channels = wav_le16(buf + off + 2);
            sample_rate = wav_le32(buf + off + 4);
            bits_per_sample = wav_le16(buf + off + 14);
            if (audio_format != 1 || bits_per_sample != 16) {
                printf("play_wave: unsupported format (fmt=%u, bits=%u)\r\n", audio_format, bits_per_sample);
                return -1;
            }
        } else if (memcmp(chunk_id, "data", 4) == 0) {
            data = buf + off;
            data_size = chunk_size;
        }

        off += chunk_size + (chunk_size & 1U);
    }

    if (data == NULL || data_size == 0 || channels == 0 || sample_rate == 0) {
        printf("play_wave: missing fmt/data chunk\r\n");
        return -1;
    }

    int ret = wave_player_stop();
#if defined(CONFIG_PVMP3DEC) && !defined(CONFIG_BSP_AUDIO_PCM)
    if (ret == 0) {
        ret = mp3_player_stop();
    }
#endif
    if (ret != 0) {
        return ret;
    }
    return wave_player_play_one_wave(data, data_size, sample_rate, (uint8_t)channels, false, false);
}

static int wave_player_play_wave_buffer(const uint8_t *buf, size_t len)
{
    return wave_player_play_wave_buffer_internal(buf, len);
}

static int cmd_audio_play0(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return wave_player_play_wave_buffer(gwave_src_buffer0Data, gwave_src_buffer0Size);
}

static int cmd_audio_play1(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return wave_player_play_wave_buffer(gwave_src_buffer1Data, gwave_src_buffer1Size);
}
#endif

#if !defined(CONFIG_BSP_AUDIO_PCM)
SHELL_CMD_EXPORT_ALIAS(cmd_audio_start, audio_start, "start audio player");
SHELL_CMD_EXPORT_ALIAS(cmd_audio_stop, audio_stop, "stop audio player");
#endif
#if WAVE_PLAYER_CODEC_REG_CLI && !defined(CONFIG_BSP_AUDIO_PCM)
SHELL_CMD_EXPORT_ALIAS(cmd_codec_reg, codec_reg, "read/write codec registers: codec_reg <r|w> <play|cap> <reg> [value] [width]");
#endif
#if WAVE_PLAYER_ENABLE_REC && !defined(CONFIG_BSP_AUDIO_PCM)
SHELL_CMD_EXPORT_ALIAS(cmd_rec_start, rec_start, "start recording: rec_start <duration_ms>");
SHELL_CMD_EXPORT_ALIAS(cmd_rec_play, rec_play, "play recorded RX slot: rec_play slot<N>");
SHELL_CMD_EXPORT_ALIAS(cmd_rec_dump_flash, rec_dump_flash, "dump last record buffer to flash: rec_dump_flash [flash_addr] [max_bytes]");
SHELL_CMD_EXPORT_ALIAS(cmd_rec_en, rec_en, "enable/disable record path: rec_en <0|1>");
#endif
#if WAVE_PLAYER_TEST_WAVE && !defined(CONFIG_BSP_AUDIO_PCM)
SHELL_CMD_EXPORT_ALIAS(cmd_audio_play0, audio_play0, "play embedded wave buffer 0");
SHELL_CMD_EXPORT_ALIAS(cmd_audio_play1, audio_play1, "play embedded wave buffer 1");
#endif

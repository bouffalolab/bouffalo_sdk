/* SPDX-License-Identifier: Apache-2.0 */
#include "audio_pcm_transport.h"
#include "bflb_l1c.h"
#include "bflb_mtimer.h"
#include "board.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bflb_i2c.h"
#include "shell.h"

wave_player_playback_frame_cb_t playback_frame_cb;
void *playback_frame_user_data;
volatile uint32_t playback_flush_epoch;
static UBaseType_t playback_task_priority = 3;

#if !defined(CONFIG_BSP_AUDIO_PCM)
static int wave_player_set_playback_callback_internal(wave_player_playback_frame_cb_t cb, void *user_data)
{
    playback_frame_cb = cb;
    playback_frame_user_data = user_data;
    return 0;
}

int wave_player_set_playback_callback(wave_player_playback_frame_cb_t cb, void *user_data)
{
    return wave_player_set_playback_callback_internal(cb, user_data);
}
#endif

#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
#define WAVE_PLAYER_BUILTIN_CODEC_AVAILABLE 1
#else
#define WAVE_PLAYER_BUILTIN_CODEC_AVAILABLE 0
#endif

void wave_player_dump_stack(void)
{
#if (INCLUDE_uxTaskGetStackHighWaterMark == 1)
    printf("stack current=%u\r\n", (unsigned)uxTaskGetStackHighWaterMark(NULL));
    if (g_audio.wave_task != NULL) {
        printf("stack wave_task=%u\r\n", (unsigned)uxTaskGetStackHighWaterMark(g_audio.wave_task));
    }
    if (g_audio.wave_src_task != NULL) {
        printf("stack wave_src=%u\r\n", (unsigned)uxTaskGetStackHighWaterMark(g_audio.wave_src_task));
    }
#if WAVE_PLAYER_ENABLE_REC
    if (g_audio.cap_task != NULL) {
        printf("stack audio_cap=%u\r\n", (unsigned)uxTaskGetStackHighWaterMark(g_audio.cap_task));
    }
#endif
#else
    printf("stack watermark not enabled (INCLUDE_uxTaskGetStackHighWaterMark=0)\r\n");
#endif
}

static void rb_lock(void)
{
    taskENTER_CRITICAL();
}

static void rb_unlock(void)
{
    taskEXIT_CRITICAL();
}

#if WAVE_PLAYER_ENABLE_REC
static bool wave_player_capture_layout_valid(wave_player_capture_layout_t layout, uint8_t channels)
{
    return channels > 0U && channels <= AUDIO_CODEC_MAX_SLOTS &&
           ((layout.mic_mask | layout.ref_mask) >> channels) == 0U && (layout.mic_mask & layout.ref_mask) == 0U;
}

#endif

static wave_player_backend_t wave_player_resolve_backend(wave_player_backend_t requested,
                                                         wave_player_backend_t configured, bool has_i2s_path,
                                                         bool has_bl_path)
{
    if (requested != WAVE_PLAYER_BACKEND_AUTO) {
        if (requested == WAVE_PLAYER_BACKEND_I2S_CODEC) {
            return has_i2s_path ? requested : WAVE_PLAYER_BACKEND_AUTO;
        }
        if (requested == WAVE_PLAYER_BACKEND_BL_CODEC) {
            return has_bl_path ? requested : WAVE_PLAYER_BACKEND_AUTO;
        }
        return requested;
    }
    if (configured != WAVE_PLAYER_BACKEND_AUTO) {
        if (configured == WAVE_PLAYER_BACKEND_I2S_CODEC) {
            return has_i2s_path ? configured : WAVE_PLAYER_BACKEND_AUTO;
        }
        if (configured == WAVE_PLAYER_BACKEND_BL_CODEC) {
            return has_bl_path ? configured : WAVE_PLAYER_BACKEND_AUTO;
        }
        return configured;
    }
    if (has_i2s_path) {
        return WAVE_PLAYER_BACKEND_I2S_CODEC;
    }
    if (has_bl_path) {
        return WAVE_PLAYER_BACKEND_BL_CODEC;
    }
    return WAVE_PLAYER_BACKEND_AUTO;
}

/* Initialize audio output */
int audio_pcm_engine_init(const audio_pcm_hw_cfg_t *hw_cfg)
{
    audio_codec_cfg_t play_codec_cfg = {
        .sample_rate_hz = 48000,
        .channels = 2,
        .i2s_fmt = AUDIO_CODEC_I2S_FMT_I2S,
        .bits = AUDIO_CODEC_BITS_16,
        .codec_master = false,
        .enable_adc = false,
        .enable_dac = true,
        .work_mode = AUDIO_CODEC_WORK_MODE_CODEC,
    };
    audio_codec_cfg_t cap_codec_cfg = play_codec_cfg;
    cap_codec_cfg.channels = 1;
    cap_codec_cfg.enable_adc = true;
    cap_codec_cfg.enable_dac = false;
    cap_codec_cfg.mic_input_mode = AUDIO_CODEC_MIC_INPUT_DIFF;

    const char *audac_name = NULL;
    const char *auadc_name = NULL;
    bool need_ext_play = false;
    bool need_ext_cap = false;
    bool need_bl_play = false;
    bool need_bl_cap = false;

    if (hw_cfg == NULL) {
        printf("wave_player_init: invalid hw cfg\r\n");
        return -1;
    }
    if (hw_cfg->playback_task_priority >= configMAX_PRIORITIES ||
        hw_cfg->capture_task_priority >= configMAX_PRIORITIES) {
        printf("wave_player_init: invalid task priority\r\n");
        return -1;
    }
    if (g_audio.sem_tx_dma_done != NULL) {
        printf("wave_player_init: already initialized\r\n");
        return -1;
    }
    playback_task_priority = hw_cfg->playback_task_priority ? hw_cfg->playback_task_priority : 3;

    audac_name = (hw_cfg->audac_dev_name != NULL) ? hw_cfg->audac_dev_name : "audac";
    auadc_name = (hw_cfg->auadc_dev_name != NULL) ? hw_cfg->auadc_dev_name : "auadc";

    g_audio.playback_backend =
        wave_player_resolve_backend(hw_cfg->playback_backend, WAVE_PLAYER_PLAYBACK_BACKEND_DEFAULT,
                                    (hw_cfg->i2s_dev_name != NULL && hw_cfg->i2c_dev_name != NULL),
                                    WAVE_PLAYER_BUILTIN_CODEC_AVAILABLE);
    g_audio.capture_backend =
        wave_player_resolve_backend(hw_cfg->capture_backend, WAVE_PLAYER_CAPTURE_BACKEND_DEFAULT,
                                    (hw_cfg->i2s_dev_name != NULL && hw_cfg->i2c_dev_name != NULL),
                                    WAVE_PLAYER_BUILTIN_CODEC_AVAILABLE);

    if (g_audio.playback_backend == WAVE_PLAYER_BACKEND_AUTO || g_audio.capture_backend == WAVE_PLAYER_BACKEND_AUTO) {
        printf("wave_player_init: backend resolution failed\r\n");
        return -1;
    }

    need_ext_play = (g_audio.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC);
    need_ext_cap = (g_audio.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC);
    need_bl_play = (g_audio.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC);
    need_bl_cap = (g_audio.capture_backend == WAVE_PLAYER_BACKEND_BL_CODEC);

    g_audio.i2s_dev = ((need_ext_play || need_ext_cap) && hw_cfg->i2s_dev_name != NULL) ?
                          bflb_device_get_by_name(hw_cfg->i2s_dev_name) :
                          NULL;
    g_audio.i2c_dev = ((need_ext_play || need_ext_cap) && hw_cfg->i2c_dev_name != NULL) ?
                          bflb_device_get_by_name(hw_cfg->i2c_dev_name) :
                          NULL;
    g_audio.audac_dev = need_bl_play ? bflb_device_get_by_name(audac_name) : NULL;
    g_audio.auadc_dev = need_bl_cap ? bflb_device_get_by_name(auadc_name) : NULL;
    g_audio.dma_ch_tx = NULL;
    g_audio.dma_ch_rx = NULL;

    if ((need_ext_play || need_ext_cap) && g_audio.i2s_dev == NULL) {
        printf("i2s device not found: %s\r\n", (hw_cfg->i2s_dev_name != NULL) ? hw_cfg->i2s_dev_name : "(null)");
        return -1;
    }
    if ((need_ext_play || need_ext_cap) && g_audio.i2c_dev == NULL) {
        printf("i2c device not found: %s\r\n", (hw_cfg->i2c_dev_name != NULL) ? hw_cfg->i2c_dev_name : "(null)");
        return -1;
    }
    if (need_bl_play && g_audio.audac_dev == NULL) {
        printf("audac device not found: %s\r\n", audac_name);
        return -1;
    }
    if (need_bl_cap && g_audio.auadc_dev == NULL) {
        printf("auadc device not found: %s\r\n", auadc_name);
        return -1;
    }

    memset(&g_audio.play_codec, 0, sizeof(g_audio.play_codec));
    memset(&g_audio.cap_codec, 0, sizeof(g_audio.cap_codec));

    if (need_ext_play || need_ext_cap) {
        board_i2s_codec_gpio_init();
        bflb_i2c_init(g_audio.i2c_dev, 200000);

        audio_codec_dev_t ext_codec = { 0 };
        audio_codec_cfg_t ext_codec_cfg = need_ext_play ? play_codec_cfg : cap_codec_cfg;
        if (AUDIO_CODEC_TYPE_UNKNOWN == audio_codec_scan(g_audio.i2c_dev, &ext_codec)) {
            printf("audio codec scan failed\r\n");
            return -1;
        }

        if (hw_cfg->required_ext_codec_type != AUDIO_CODEC_TYPE_UNKNOWN &&
            ext_codec.type != hw_cfg->required_ext_codec_type) {
            printf("audio codec mismatch: required type=%u, found %s (type=%u)\r\n",
                   (unsigned)hw_cfg->required_ext_codec_type, ext_codec.name != NULL ? ext_codec.name : "unknown",
                   (unsigned)ext_codec.type);
            return -1;
        }

        if (ext_codec.type == AUDIO_CODEC_TYPE_JY6316 || ext_codec.type == AUDIO_CODEC_TYPE_JY6416) {
#if WAVE_PLAYER_I2S_DSP_MODE
#if (WAVE_PLAYER_FIX_SAMPLE_RATE > 0U)
            ext_codec_cfg.sample_rate_hz = (uint32_t)WAVE_PLAYER_FIX_SAMPLE_RATE;
#endif
            ext_codec_cfg.i2s_fmt = AUDIO_CODEC_I2S_FMT_DSP;
            ext_codec_cfg.bits = AUDIO_CODEC_BITS_16;
            ext_codec_cfg.channels = ext_codec.type == AUDIO_CODEC_TYPE_JY6416 ? 6U : 4U;
#if WAVE_PLAYER_ENABLE_REC
            if (need_ext_cap && WAVE_PLAYER_REC_CHANNELS < ext_codec_cfg.channels) {
                printf("capture buffers too small for %u slots\r\n", (unsigned)ext_codec_cfg.channels);
                return -1;
            }
#endif
#else
            printf("JY6316/JY6416 requires CONFIG_I2S_DSP_MODE=1\r\n");
            return -1;
#endif
        } else if (ext_codec.type == AUDIO_CODEC_TYPE_JY6166) {
#if WAVE_PLAYER_I2S_DSP_MODE
            ext_codec_cfg.i2s_fmt = AUDIO_CODEC_I2S_FMT_DSP;
            ext_codec_cfg.bits = AUDIO_CODEC_BITS_16;
#else
            ext_codec_cfg.i2s_fmt = AUDIO_CODEC_I2S_FMT_LEFT_J;
            ext_codec_cfg.bits = AUDIO_CODEC_BITS_32;
#endif
            ext_codec_cfg.channels =
                need_ext_cap ? wave_player_default_capture_channels() : wave_player_default_playback_channels();
        }

        ext_codec_cfg.enable_dac = need_ext_play;
        ext_codec_cfg.enable_adc = need_ext_cap;
        if (need_ext_cap) {
            ext_codec_cfg.mic_input_mode = cap_codec_cfg.mic_input_mode;
        }
        if (0 != audio_codec_init(&ext_codec, &ext_codec_cfg)) {
            printf("audio codec init failed\r\n");
            return -1;
        }

        if (need_ext_play) {
            g_audio.play_codec = ext_codec;
        }

        if (need_ext_cap) {
            g_audio.cap_codec = ext_codec;
        }

        printf("audio codec ready: %s (0x%02x)\r\n", ext_codec.name, ext_codec.i2c_addr);
    }

#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (need_bl_play) {
        board_audac_gpio_init();
        audio_codec_bl_hw_cfg_t bl_play_cfg = {
            .audac = g_audio.audac_dev,
            .auadc = NULL,
        };
        if (audio_codec_open_builtin(&g_audio.play_codec, &bl_play_cfg) != 0 ||
            audio_codec_init(&g_audio.play_codec, &play_codec_cfg) != 0) {
            printf("wave_player_init: builtin playback codec init failed\r\n");
            return -1;
        }
        printf("audio codec ready: %s (builtin playback)\r\n", g_audio.play_codec.name);
    }

    if (need_bl_cap) {
        board_auadc_gpio_init();
        audio_codec_bl_hw_cfg_t bl_cap_cfg = {
            .audac = NULL,
            .auadc = g_audio.auadc_dev,
        };
        if (audio_codec_open_builtin(&g_audio.cap_codec, &bl_cap_cfg) != 0 ||
            audio_codec_init(&g_audio.cap_codec, &cap_codec_cfg) != 0) {
            printf("wave_player_init: builtin capture codec init failed\r\n");
            return -1;
        }
        printf("audio codec ready: %s (builtin capture)\r\n", g_audio.cap_codec.name);
    }
#endif

    g_audio.src_hz = play_codec_cfg.sample_rate_hz;
    g_audio.out_hz = play_codec_cfg.sample_rate_hz;
    g_audio.cap_hz = cap_codec_cfg.sample_rate_hz;
    g_audio.out_channels = wave_player_default_playback_channels();
    g_audio.cap_channels = wave_player_default_capture_channels();
#if WAVE_PLAYER_ENABLE_REC
    g_audio.capture_layout = hw_cfg->capture_layout;
#if defined(CONFIG_AUDIO_CODEC_JY6416_ENABLE)
    /* The single-ADC variant lacks the last two microphone slots. */
    if (g_audio.cap_codec.type == AUDIO_CODEC_TYPE_JY6316 && g_audio.capture_layout.mic_mask == 0x3cU) {
        g_audio.capture_layout.mic_mask = 0x0cU;
    }
#endif
    if (!wave_player_capture_layout_valid(g_audio.capture_layout, g_audio.cap_channels)) {
        printf("wave_player_init: invalid capture channel layout\r\n");
        return -1;
    }
#endif
    g_audio.tx_slot_count = g_audio.out_channels;
    g_audio.tx_slot_word_bytes = (uint8_t)sizeof(int16_t);
    audio_controls_config_t controls = {
        .playback = &g_audio.play_codec,
        .capture = &g_audio.cap_codec,
        .speaker_mask = hw_cfg->speaker_mask,
#if WAVE_PLAYER_ENABLE_REC
        .mic_mask = (uint16_t)g_audio.capture_layout.mic_mask,
        .ref_mask = (uint16_t)g_audio.capture_layout.ref_mask,
#if (defined(BL616) || defined(BL616CL)) && !WAVE_PLAYER_I2S_DSP_MODE
        /* With 16-bit LR merge the first DMA halfword is the right ADC.
         * ES8388 ADC controls address the left channel first. */
        .capture_lr_swapped =
            need_ext_cap && g_audio.cap_channels == 2U && g_audio.cap_codec.type == AUDIO_CODEC_TYPE_ES8388,
#endif
#endif
        .tx_slots = g_audio.tx_slot_count,
        .tx_slot_bytes = g_audio.tx_slot_word_bytes,
    };
    if (audio_controls_init(&controls) != 0) {
        printf("wave_player_init: device control setup failed\r\n");
        return -1;
    }
    dma_mgr_request_t dma_request = {
        .periph = need_ext_play ? g_audio.i2s_dev : g_audio.audac_dev,
        .event = DMA_MGR_EVENT_TX,
    };
    if (dma_mgr_request(&dma_request, &g_audio.dma_ch_tx) < 0 ||
        dma_mgr_get_periph_info(g_audio.dma_ch_tx, &g_audio.dma_tx_info) < 0) {
        printf("wave_player_init: playback DMA allocation failed\r\n");
        goto fail;
    }
#if WAVE_PLAYER_ENABLE_REC
    dma_request.periph = need_ext_cap ? g_audio.i2s_dev : g_audio.auadc_dev;
    dma_request.event = DMA_MGR_EVENT_RX;
    if (dma_mgr_request(&dma_request, &g_audio.dma_ch_rx) < 0 ||
        dma_mgr_get_periph_info(g_audio.dma_ch_rx, &g_audio.dma_rx_info) < 0) {
        printf("wave_player_init: capture DMA allocation failed\r\n");
        goto fail;
    }
#endif
    g_audio.sem_tx_dma_done = xSemaphoreCreateBinary();
    g_audio.sem_wave_rb_space = xSemaphoreCreateBinary();
    if (g_audio.sem_tx_dma_done == NULL || g_audio.sem_wave_rb_space == NULL) {
        printf("wave_player_init: playback semaphore alloc failed\r\n");
        goto fail;
    }

    Ring_Buffer_Init(&g_audio.wave_rb, g_audio.wave_src_buf, sizeof(g_audio.wave_src_buf), rb_lock, rb_unlock);
    wave_player_diag_reset();

#if WAVE_PLAYER_ENABLE_REC
    g_audio.sem_rx_dma_done = xSemaphoreCreateBinary();
    if (g_audio.sem_rx_dma_done == NULL) {
        printf("wave_player_init: capture semaphore alloc failed\r\n");
        goto fail;
    }
    if (g_audio.cap_queue == NULL) {
        g_audio.cap_queue = xQueueCreate((UBaseType_t)(WAVE_PLAYER_CAP_DMA_BLOCKS * 2U), sizeof(cap_msg_t));
    }
    if (g_audio.cap_queue == NULL) {
        printf("wave_player_init: cap queue alloc failed\r\n");
        goto fail;
    }
    /* VAD callback path is heavier than plain copy; keep capture task stack sufficient. */
    UBaseType_t capture_priority = hw_cfg->capture_task_priority ? hw_cfg->capture_task_priority : 2;
    if (xTaskCreate(audio_cap_proc, (char *)"audio_cap", 1280, NULL, capture_priority, &g_audio.cap_task) != pdPASS) {
        printf("wave_player_init: capture task alloc failed\r\n");
        goto fail;
    }
#endif

    return 0;

fail:
    audio_controls_reset();
    if (g_audio.dma_ch_rx != NULL) {
        (void)dma_mgr_release(g_audio.dma_ch_rx);
        g_audio.dma_ch_rx = NULL;
    }
    if (g_audio.dma_ch_tx != NULL) {
        (void)dma_mgr_release(g_audio.dma_ch_tx);
        g_audio.dma_ch_tx = NULL;
    }
#if WAVE_PLAYER_ENABLE_REC
    /* Task creation is the last allocation; no capture task runs on failure. */
    g_audio.cap_task = NULL;
    if (g_audio.cap_queue != NULL) {
        vQueueDelete(g_audio.cap_queue);
        g_audio.cap_queue = NULL;
    }
    if (g_audio.sem_rx_dma_done != NULL) {
        vSemaphoreDelete(g_audio.sem_rx_dma_done);
        g_audio.sem_rx_dma_done = NULL;
    }
#endif
    if (g_audio.sem_wave_rb_space != NULL) {
        vSemaphoreDelete(g_audio.sem_wave_rb_space);
        g_audio.sem_wave_rb_space = NULL;
    }
    if (g_audio.sem_tx_dma_done != NULL) {
        vSemaphoreDelete(g_audio.sem_tx_dma_done);
        g_audio.sem_tx_dma_done = NULL;
    }
    return -1;
}

static int wave_player_feed_internal(uint8_t *data, uint32_t len)
{
    uint32_t empty = Ring_Buffer_Get_Empty_Length(&g_audio.wave_rb);
    if (empty == 0) {
        /* Full is ordinary backpressure for this nonblocking API. Logging on
         * every retry can further delay the consumer. The caller owns retries. */
        return 0;
    }

    if (len > empty) {
        len = empty;
    }

    uint32_t wrote = Ring_Buffer_Write(&g_audio.wave_rb, data, len);
    WAVE_PLAYER_DIAG_NOTE_TX_SOURCE_WRITE(wrote);
    return wrote;
}

#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_feed(uint8_t *data, uint32_t len)
{
    return wave_player_feed_internal(data, len);
}
#endif

uint32_t wave_player_get_buffered_bytes(void)
{
    return Ring_Buffer_Get_Length(&g_audio.wave_rb);
}

static uint32_t wave_player_trim_buffer_internal(uint32_t max_bytes)
{
    uint32_t frame_bytes = (g_audio.src_channels ? g_audio.src_channels : 1U) * sizeof(int16_t);
    uint32_t dropped = 0;
    max_bytes -= max_bytes % frame_bytes;
    /* Serialize the read position update with the player task. Advancing
     * never passes the queued source length, including during a DMA wakeup. */
    taskENTER_CRITICAL();
    uint32_t queued = Ring_Buffer_Get_Length(&g_audio.wave_rb);
    queued -= queued % frame_bytes;
    if (queued > max_bytes) {
        dropped = Ring_Buffer_Advance_Read(&g_audio.wave_rb, queued - max_bytes);
    }
    taskEXIT_CRITICAL();
    return dropped;
}

#if !defined(CONFIG_BSP_AUDIO_PCM)
uint32_t wave_player_trim_buffer(uint32_t max_bytes)
{
    uint32_t discarded = wave_player_trim_buffer_internal(max_bytes);
    return discarded;
}
#endif

static void wave_player_flush_internal(void)
{
    taskENTER_CRITICAL();
    Ring_Buffer_Reset(&g_audio.wave_rb);
    playback_flush_epoch++;
    g_audio.playback_eos = false;
    g_audio.drain_fence_valid = false;
    taskEXIT_CRITICAL();
    WAVE_PLAYER_DIAG_RESET_TX_SOURCE_SEEN();
    if (g_audio.sem_wave_rb_space != NULL) {
        xSemaphoreGive(g_audio.sem_wave_rb_space);
    }
}

#if !defined(CONFIG_BSP_AUDIO_PCM)
void wave_player_flush(void)
{
    wave_player_flush_internal();
}

#endif

/* Start audio output */
int audio_pcm_start_task(void)
{
    if (g_audio.wave_task != NULL) {
        printf("wave_player already started\r\n");
        if (g_audio.paused) {
            if (g_audio.startup_buffered && !g_audio.playback_primed) {
                g_audio.paused = false;
                return 0;
            }
            int result = audio_io_resume(true);
            if (result != 0) {
                return result;
            }
            g_audio.paused = false;
        }
        return 0;
    }

#if !defined(CONFIG_BSP_AUDIO_PCM)
    if (g_audio.startup_buffered) {
        /* Keep RX running while preparing the first TX buffers. */
        audio_io_pause();
        bflb_dma_channel_stop(g_audio.dma_ch_tx);
        bflb_dma_channel_tcint_clear(g_audio.dma_ch_tx);
        g_audio.tx_dma_completions = 0;
    }
#endif
    Ring_Buffer_Reset(&g_audio.wave_rb);
    WAVE_PLAYER_DIAG_RESET_TX_SOURCE_SEEN();

    g_audio.stop = false;
    g_audio.paused = false;
    g_audio.playback_primed = false;
    g_audio.tx_ready = 0;
    g_audio.playback_eos = false;
    g_audio.drain_fence_valid = false;
    g_audio.wave_cfg.wave_rb = &g_audio.wave_rb;
    g_audio.wave_cfg.sem_wave_rb_space = g_audio.sem_wave_rb_space;
    g_audio.wave_cfg.src_sample_rate_hz = g_audio.src_hz;
    g_audio.wave_cfg.output_sample_rate_hz = (uint32_t)g_audio.out_hz;
    g_audio.wave_cfg.tx_block_bytes = g_audio.tx_block_bytes;
    g_audio.wave_cfg.logical_tx_block_bytes = g_audio.logical_tx_block_bytes;
    g_audio.wave_cfg.src_channels = g_audio.src_channels;
    g_audio.wave_cfg.out_channels = g_audio.out_channels;
    g_audio.wave_cfg.sem_tx_dma_done = g_audio.sem_tx_dma_done;
    g_audio.wave_cfg.pcm_ping = g_audio.pcm_ping;
    g_audio.wave_cfg.pcm_pong = g_audio.pcm_pong;
    g_audio.wave_cfg.pcm_fill = pcm_fill_pcm_block;
#if defined(CONFIG_BSP_AUDIO_PCM)
    g_audio.wave_cfg.audio_stop = audio_pcm_player_cleanup;
#else
    g_audio.wave_cfg.audio_stop = audio_io_stop;
#endif
    if (xTaskCreate(audio_pcm_playback_task, (char *)"pcm_play", WAVE_PLAYER_TASK_STACK_DEPTH, &g_audio.wave_cfg,
                    playback_task_priority, &g_audio.wave_task) != pdPASS) {
        printf("wave_player: create task failed\r\n");
        g_audio.wave_task = NULL;
#if defined(CONFIG_BSP_AUDIO_PCM)
        audio_pcm_player_cleanup();
#else
        audio_io_stop();
#endif
        return -1;
    }

    return 0;
}

bool wave_player_is_running(void)
{
    return g_audio.wave_task != NULL && !g_audio.stop;
}

/* Stop audio output */
int audio_pcm_stop_task(uint32_t timeout_ms)
{
    uint64_t started = bflb_mtimer_get_time_us();
    if (g_audio.wave_task != NULL && g_audio.wave_task == xTaskGetCurrentTaskHandle()) {
        return -EDEADLK;
    }
    if (g_audio.wave_task == NULL) {
        if (g_audio.io_started && !audio_pcm_keep_capture()) {
            audio_io_stop();
        }
        return 0;
    }
    /* enable audio output to wakeup player thead to exit */
    if (g_audio.paused) {
        (void)audio_io_resume(false);
    }
    taskENTER_CRITICAL();
    g_audio.stop = true;
    g_audio.paused = false;
    if (g_audio.wave_task != NULL) {
        (void)xTaskNotify(g_audio.wave_task, WAVE_PLAYER_TX_DONE_NOTIFY_BIT, eSetBits);
    }
    taskEXIT_CRITICAL();
    /* Cancel a blocked source before cleanup may wait for its SD/file lock. */
    if (g_audio.sem_wave_rb_space != NULL) {
        xSemaphoreGive(g_audio.sem_wave_rb_space);
    }
    while (g_audio.wave_task != NULL) {
        if (timeout_ms != UINT32_MAX && bflb_mtimer_get_time_us() - started >= (uint64_t)timeout_ms * 1000U) {
            return -ETIMEDOUT;
        }
        vTaskDelay(1);
    }
    return 0;
}

static int cmd_audio_info(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    uint8_t volume;
    char volume_text[12];
    if (wave_player_get_speaker_volume(&volume) == 0) {
        snprintf(volume_text, sizeof(volume_text), "%u", volume);
    } else {
        strcpy(volume_text, "mixed");
    }
    printf("audio: playing=%u play=%s cap=%s src_hz=%u play_hz=%u cap_hz=%u out_ch=%u cap_ch=%u "
           "tx=%u/%u slot=%ux%u speaker_vol=%s speaker_mute=%u mic_mute=%u\r\n",
           (g_audio.wave_task != NULL) ? 1U : 0U, wave_player_backend_name(g_audio.playback_backend),
           wave_player_backend_name(g_audio.capture_backend), g_audio.src_hz, g_audio.out_hz, g_audio.cap_hz,
           g_audio.out_channels, g_audio.cap_channels, g_audio.logical_tx_block_bytes, g_audio.tx_block_bytes,
           g_audio.tx_slot_count, g_audio.tx_slot_word_bytes, volume_text, wave_player_get_speaker_mute() ? 1U : 0U,
           wave_player_get_mic_mute() ? 1U : 0U);
    return 0;
}

static int cmd_audio_stack(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    wave_player_dump_stack();
    return 0;
}

static int cmd_audio_diag(int argc, char **argv)
{
#if !WAVE_PLAYER_DIAG
    (void)argc;
    (void)argv;
    printf("audio_diag: disabled (CONFIG_WAVE_PLAYER_DIAG not enabled)\r\n");
    return 0;
#else
    if (argc >= 2 && strcmp(argv[1], "clr") == 0) {
        wave_player_diag_reset();
        printf("audio_diag: cleared\r\n");
        return 0;
    }

    uint32_t tx_isr = g_wave_diag.tx_isr_cnt;
    uint32_t tx_take = g_wave_diag.tx_sem_take_cnt;
    uint32_t tx_fill = g_wave_diag.tx_fill_cnt;
    uint32_t tx_gap = (tx_isr >= tx_take) ? (tx_isr - tx_take) : 0U;

    printf("audio_diag: tx_isr=%lu, tx_sem_take=%lu, tx_fill=%lu, tx_gap=%lu, tx_gap_max=%lu\r\n",
           (unsigned long)tx_isr, (unsigned long)tx_take, (unsigned long)tx_fill, (unsigned long)tx_gap,
           (unsigned long)g_wave_diag.tx_isr_sem_gap_max);
    printf("audio_diag: tx_refill_miss=%lu, tx_refill_isr_delta_max=%lu\r\n",
           (unsigned long)g_wave_diag.tx_refill_miss_cnt, (unsigned long)g_wave_diag.tx_refill_isr_delta_max);
    printf("audio_diag: tx_rb_under=%lu (%lu bytes), tx_resample_pad=%lu (%lu bytes)\r\n",
           (unsigned long)g_wave_diag.tx_rb_under_cnt, (unsigned long)g_wave_diag.tx_rb_under_bytes,
           (unsigned long)g_wave_diag.tx_resample_pad_cnt, (unsigned long)g_wave_diag.tx_resample_pad_bytes);
    printf("audio_diag: tx_hw_fifo_under=%lu, tx_hw_fifo_over=%lu\r\n", (unsigned long)g_wave_diag.tx_hw_fifo_under_cnt,
           (unsigned long)g_wave_diag.tx_hw_fifo_over_cnt);
    printf("audio_diag: rx_isr=%lu, rx_q_ok=%lu, rx_q_fail=%lu, rx_q_depth_max=%lu\r\n",
           (unsigned long)g_wave_diag.rx_isr_cnt, (unsigned long)g_wave_diag.rx_q_send_ok,
           (unsigned long)g_wave_diag.rx_q_send_fail, (unsigned long)g_wave_diag.rx_q_depth_max);
    printf("audio_diag: rx_msg_lag_max=%lu, rx_overrun_risk=%lu\r\n", (unsigned long)g_wave_diag.rx_msg_lag_max,
           (unsigned long)g_wave_diag.rx_msg_overrun_risk_cnt);
    return 0;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_audio_info, audio_info, "show audio player status");
SHELL_CMD_EXPORT_ALIAS(cmd_audio_stack, audio_stack, "show audio stack high watermarks");
SHELL_CMD_EXPORT_ALIAS(cmd_audio_diag, audio_diag, "show/reset audio diagnostics: audio_diag [clr]");
int audio_pcm_engine_resume_tx(void)
{
    wave_player_tx_reset(g_audio.tx_ready);
    bflb_dma_channel_tcint_clear(g_audio.dma_ch_tx);
    bflb_dma_channel_start(g_audio.dma_ch_tx);
    int result = audio_io_resume(true);
    if (result != 0) {
        bflb_dma_channel_stop(g_audio.dma_ch_tx);
        g_audio.stop = true;
    }
    return result;
}

uint32_t audio_pcm_engine_begin_drain(void)
{
    taskENTER_CRITICAL();
    g_audio.playback_eos = true;
    uint32_t epoch = playback_flush_epoch;
    taskEXIT_CRITICAL();
    return epoch;
}

int audio_pcm_engine_drain_status(uint32_t epoch)
{
    taskENTER_CRITICAL();
    int result = -EAGAIN;
    if (epoch != playback_flush_epoch || !g_audio.playback_eos) {
        result = -ECANCELED;
    } else if (g_audio.stop || !g_audio.wave_task) {
        result = -EIO;
    } else if (g_audio.drain_fence_valid &&
               g_audio.tx_dma_completions - g_audio.drain_start_completion >= g_audio.drain_periods &&
               !wave_player_tx_drain_pending()) {
        result = 0;
    }
    taskEXIT_CRITICAL();
    return result;
}

#if !defined(CONFIG_BSP_AUDIO_PCM)
void audio_pcm_player_started(void)
{
    if (g_audio.startup_buffered) {
        while (g_audio.paused && !g_audio.stop) {
            vTaskDelay(1);
        }
        if (!g_audio.stop) {
            (void)audio_pcm_engine_resume_tx();
        }
    }
}
#endif

#if defined(CONFIG_BSP_AUDIO_PCM)
/* Keep transport state private while the PCM owner manages logical sessions. */
audio_codec_dev_t *audio_pcm_engine_codec(audio_pcm_direction_t direction)
{
    return direction == AUDIO_PCM_CAPTURE ? &g_audio.cap_codec : &g_audio.play_codec;
}

void audio_pcm_engine_snapshot(audio_pcm_engine_state_t *state)
{
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    taskENTER_CRITICAL();
    memset(state, 0, sizeof(*state));
    state->playback_running = g_audio.wave_task != NULL;
    state->called_from_audio_task = self != NULL && self == g_audio.wave_task;
    state->stopped = g_audio.stop;
    state->muted = audio_controls_playback_is_muted();
    state->tx_total_samples = g_audio.tx_total_samples;
    state->tx_period_samples = g_audio.tx_period_samples;
#if WAVE_PLAYER_ENABLE_REC
    state->called_from_audio_task = state->called_from_audio_task || (self != NULL && self == g_audio.cap_task);
    state->capture_sequence = g_audio.cap_isr_seq;
    state->capture_epoch = g_audio.cap_epoch;
#endif
    taskEXIT_CRITICAL();
}

void audio_pcm_engine_get_caps(audio_pcm_caps_t *caps)
{
    memset(caps, 0, sizeof(*caps));
    caps->speaker_mask = audio_controls_get_speaker_mask();
    caps->mic_mask = audio_controls_get_mic_mask();
    caps->playback_supported = true;
    caps->bits_per_sample = 16;
    caps->playback_channels = wave_player_default_playback_channels();
    caps->playback_source_channels_max = 2;
    caps->fixed_sample_rate_hz = WAVE_PLAYER_FIX_SAMPLE_RATE;
    caps->playback_period_samples_max = WAVE_PLAYER_OUT_SAMPLES;
#if WAVE_PLAYER_ENABLE_REC
    caps->capture_supported = g_audio.dma_ch_rx != NULL;
    caps->capture_channels = wave_player_default_capture_channels();
    caps->capture_block_samples = WAVE_PLAYER_CAP_MAX_SAMPLES_PER_CH;
    caps->capture_layout = g_audio.capture_layout;
#endif
}

void audio_pcm_engine_attach(
#if WAVE_PLAYER_ENABLE_REC
    wave_player_rec_cb_t capture,
#endif
    wave_player_playback_frame_cb_t playback, bool capture_enabled)
{
    playback_frame_cb = playback;
    playback_frame_user_data = NULL;
#if WAVE_PLAYER_ENABLE_REC
    g_audio.rec_enable = capture_enabled;
    g_audio.rec_cb = capture;
    g_audio.rec_cb_user_data = NULL;
#else
    (void)capture_enabled;
#endif
}

void audio_pcm_engine_detach(void)
{
    audio_pcm_engine_attach(
#if WAVE_PLAYER_ENABLE_REC
        NULL,
#endif
        NULL, false);
}

void audio_pcm_engine_capture_enable(bool enabled)
{
#if WAVE_PLAYER_ENABLE_REC
    g_audio.rec_enable = enabled;
#else
    (void)enabled;
#endif
}

int audio_pcm_engine_configure(uint32_t rate, uint32_t period, uint8_t channels)
{
    int result = wave_player_config_internal(rate, period * wave_player_default_playback_channels() * sizeof(int16_t),
                                             0, channels);
    if (!result && (!g_audio.io_started || g_audio.out_hz != rate || g_audio.src_channels != channels
#if WAVE_PLAYER_ENABLE_REC
                    || (g_audio.dma_ch_rx != NULL && g_audio.cap_hz != rate)
#endif
                        )) {
        result = -ENOTSUP;
    }
    return result;
}

int audio_pcm_engine_start_playback(uint8_t channels)
{
    g_audio.src_channels = channels;
    /* Prime stopped TX blocks while capture and its serial clock continue. */
    audio_io_pause();
    bflb_dma_channel_stop(g_audio.dma_ch_tx);
    bflb_dma_channel_tcint_clear(g_audio.dma_ch_tx);
    g_audio.tx_dma_completions = 0;
    return audio_pcm_start_task();
}

int audio_pcm_engine_stop(uint32_t timeout_ms)
{
    return audio_pcm_stop_task(timeout_ms);
}

void audio_pcm_engine_stop_io(void)
{
    audio_io_stop();
}

int audio_pcm_engine_write(const void *samples, size_t bytes, uint32_t frame_bytes)
{
    uint32_t capacity = Ring_Buffer_Get_Empty_Length(&g_audio.wave_rb);
    size_t writable = bytes < capacity ? bytes : capacity;
    writable -= writable % frame_bytes;
    if (writable) {
        taskENTER_CRITICAL();
        /* A new write supersedes EOF, including after an interrupted drain. */
        g_audio.playback_eos = false;
        g_audio.drain_fence_valid = false;
        taskEXIT_CRITICAL();
    }
    return wave_player_feed_internal((uint8_t *)(uintptr_t)samples, (uint32_t)writable);
}

void audio_pcm_engine_flush(void)
{
    wave_player_flush_internal();
}

uint32_t audio_pcm_engine_trim(uint32_t max_bytes)
{
    return wave_player_trim_buffer_internal(max_bytes);
}
#endif

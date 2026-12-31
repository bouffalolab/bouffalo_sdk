/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

/* Private state shared by the PCM engine, transport and legacy frontend.
 * Session clients use audio_pcm.h, never this header. */
#include "audio_pcm_engine.h"
#include "dma_mgr.h"
#include "ring_buffer.h"
#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include <queue.h>

#ifndef CONFIG_WAVE_PLAYER_DIAG
#define WAVE_PLAYER_DIAG 0
#else
#define WAVE_PLAYER_DIAG CONFIG_WAVE_PLAYER_DIAG
#endif

typedef void (*wave_player_pcm_fill_fn)(int16_t *dst, const int16_t *src, uint32_t src_bytes, uint32_t src_channels,
                                        uint32_t dst_channels, uint32_t dst_block_bytes);

typedef void (*wave_player_reconfig_fn)(uint32_t hz, uint32_t tx_block_bytes, uint8_t channels);

typedef void (*wave_player_stop_fn)(void);

typedef struct {
    Ring_Buffer_Type *wave_rb;
    SemaphoreHandle_t sem_wave_rb_space;
    uint32_t src_sample_rate_hz;
    uint32_t output_sample_rate_hz;
    uint32_t tx_block_bytes;
    uint32_t logical_tx_block_bytes;
    uint8_t src_channels;
    uint8_t out_channels;
    SemaphoreHandle_t sem_tx_dma_done;
    int16_t *pcm_ping;
    int16_t *pcm_pong;
    wave_player_pcm_fill_fn pcm_fill;
    wave_player_stop_fn audio_stop;
    TaskHandle_t done_notify_task;
} wave_player_cfg_t;

#if WAVE_PLAYER_ENABLE_REC
typedef struct {
    uint32_t sample_rate_hz;
    uint32_t duration_ms;
    uint8_t out_channels;
    SemaphoreHandle_t sem_rx_dma_done;
    int16_t *pcm_ping;
    int16_t *pcm_pong;
    wave_player_pcm_fill_fn pcm_fill;
    wave_player_stop_fn audio_stop;
    volatile bool *rec_enable;
} recorder_cfg_t;

typedef struct {
    uint32_t block_idx;
    uint32_t nbytes;
    uint32_t hz;
    uint32_t samples_per_ch;
    uint8_t channels;
    uint32_t seq;
    uint32_t epoch;
    uint64_t first_sample_index;
} cap_msg_t;

#define WAVE_PLAYER_CAP_MAX_SAMPLES_PER_CH ((WAVE_PLAYER_REC_MAX_FS_HZ * WAVE_PLAYER_REC_FRAME_MS) / 1000U)
#define WAVE_PLAYER_CAP_MAX_SAMPLES_TOTAL  (WAVE_PLAYER_CAP_MAX_SAMPLES_PER_CH * WAVE_PLAYER_REC_CHANNELS)
#if (WAVE_PLAYER_CAP_DMA_BLOCKS < 2U)
#error "WAVE_PLAYER_CAP_DMA_BLOCKS must be >= 2"
#endif

#if WAVE_PLAYER_ENABLE_REC_RB
#define WAVE_PLAYER_REC_MAX_FRAMES  (WAVE_PLAYER_REC_MAX_FS_HZ * WAVE_PLAYER_REC_SECONDS)
#define WAVE_PLAYER_REC_MAX_SAMPLES (WAVE_PLAYER_REC_MAX_FRAMES * WAVE_PLAYER_REC_CHANNELS)
#endif
#endif

#define WAVE_PLAYER_MAX_U32(a, b)             (((a) > (b)) ? (a) : (b))
#define WAVE_PLAYER_DMA_LLI_SEGMENT_MAX_BYTES 4064U

#if WAVE_PLAYER_I2S_DSP_MODE
#if (WAVE_PLAYER_I2S_TX_SLOTS > 0U)
#define WAVE_PLAYER_TX_SLOT_MAX WAVE_PLAYER_I2S_TX_SLOTS
#elif defined(CONFIG_AUDIO_CODEC_JY6416_ENABLE)
#define WAVE_PLAYER_TX_SLOT_MAX WAVE_PLAYER_MAX_U32(WAVE_PLAYER_OUT_CHANNELS, 6U)
#elif WAVE_PLAYER_ENABLE_REC
#define WAVE_PLAYER_TX_SLOT_MAX WAVE_PLAYER_MAX_U32(WAVE_PLAYER_OUT_CHANNELS, WAVE_PLAYER_REC_CHANNELS)
#elif defined(CONFIG_AUDIO_CODEC_JY6316_ENABLE)
#define WAVE_PLAYER_TX_SLOT_MAX WAVE_PLAYER_MAX_U32(WAVE_PLAYER_OUT_CHANNELS, 4U)
#else
#define WAVE_PLAYER_TX_SLOT_MAX WAVE_PLAYER_OUT_CHANNELS
#endif
#else
#define WAVE_PLAYER_TX_SLOT_MAX WAVE_PLAYER_OUT_CHANNELS
#endif

#define WAVE_PLAYER_TX_SLOT_WORD_BYTES_MAX ((uint32_t)sizeof(int16_t))
#define WAVE_PLAYER_TX_PCM_BYTES_MAX \
    ((uint32_t)WAVE_PLAYER_OUT_SAMPLES * (uint32_t)WAVE_PLAYER_TX_SLOT_MAX * WAVE_PLAYER_TX_SLOT_WORD_BYTES_MAX)
#define WAVE_PLAYER_TX_PCM_SAMPLES_MAX \
    ((WAVE_PLAYER_TX_PCM_BYTES_MAX + (uint32_t)sizeof(int16_t) - 1U) / (uint32_t)sizeof(int16_t))
#define WAVE_PLAYER_TX_QUEUE_BLOCKS 3U
#define WAVE_PLAYER_TX_ZERO_BLOCKS  WAVE_PLAYER_TX_QUEUE_BLOCKS
#define WAVE_PLAYER_TX_TRANSFERS    (WAVE_PLAYER_TX_QUEUE_BLOCKS + WAVE_PLAYER_TX_ZERO_BLOCKS)
#define WAVE_PLAYER_TX_LLI_COUNT                                                                               \
    (WAVE_PLAYER_TX_TRANSFERS * ((WAVE_PLAYER_TX_PCM_BYTES_MAX + WAVE_PLAYER_DMA_LLI_SEGMENT_MAX_BYTES - 1U) / \
                                 WAVE_PLAYER_DMA_LLI_SEGMENT_MAX_BYTES))

typedef struct {
    struct bflb_device_s *i2s_dev;
    struct bflb_device_s *i2c_dev;
    struct bflb_device_s *audac_dev;
    struct bflb_device_s *auadc_dev;
    struct bflb_device_s *dma_ch_tx;
    struct bflb_device_s *dma_ch_rx;
    dma_mgr_periph_info_t dma_tx_info;
    dma_mgr_periph_info_t dma_rx_info;
    struct bflb_dma_channel_lli_pool_s tx_llipool[WAVE_PLAYER_TX_LLI_COUNT];
    audio_codec_dev_t play_codec;
    audio_codec_dev_t cap_codec;
    wave_player_backend_t playback_backend;
    wave_player_backend_t capture_backend;
    uint32_t src_hz;
    uint32_t out_hz;
    uint32_t cap_hz;
    uint8_t src_channels;
    uint8_t out_channels;
    uint8_t cap_channels;
    uint32_t tx_block_bytes;
    uint32_t logical_tx_block_bytes;
    uint32_t rx_block_bytes;
    uint8_t tx_slot_count;
    uint8_t tx_slot_word_bytes;
    bool io_started;
    SemaphoreHandle_t sem_tx_dma_done;
    SemaphoreHandle_t sem_wave_rb_space;
    Ring_Buffer_Type wave_rb;
    uint8_t wave_src_buf[WAVE_PLAYER_OUT_SAMPLES * WAVE_PLAYER_OUT_CHANNELS * 8 * sizeof(int16_t)];
    volatile uint32_t tx_dma_completions;
    uint64_t tx_total_samples;
    uint32_t tx_lli_count;
    uint32_t tx_period_samples;
    volatile bool stop;
    volatile bool paused;
    volatile bool playback_primed;
    bool startup_buffered;
    volatile bool playback_eos;
    volatile bool drain_fence_valid;
    uint32_t drain_start_completion;
    uint32_t drain_periods;
    /* Fixed DMA sources, separate from the end of each PCM buffer. */
    uint32_t tx_zero_words[WAVE_PLAYER_TX_ZERO_BLOCKS] __attribute__((aligned(BFLB_CACHE_LINE_SIZE)));
    /* Padding keeps the DMA end address outside the next PCM buffer. */
    int16_t pcm_ping[WAVE_PLAYER_TX_PCM_SAMPLES_MAX + 1U] __attribute__((aligned(BFLB_CACHE_LINE_SIZE)));
    int16_t pcm_pong[WAVE_PLAYER_TX_PCM_SAMPLES_MAX + 1U] __attribute__((aligned(BFLB_CACHE_LINE_SIZE)));
    int16_t pcm_spare[WAVE_PLAYER_TX_PCM_SAMPLES_MAX + 1U] __attribute__((aligned(BFLB_CACHE_LINE_SIZE)));
    /* The submitted prefix of the ready queue is visible to DMA. */
    uint32_t tx_queue_epoch;
    uint8_t tx_head;
    uint8_t tx_ready;
    uint8_t tx_submitted;
    wave_player_cfg_t wave_cfg;
    TaskHandle_t wave_task;
    TaskHandle_t wave_src_task;
#if WAVE_PLAYER_ENABLE_REC
    SemaphoreHandle_t sem_rx_dma_done;
    struct bflb_dma_channel_lli_pool_s
        rx_llipool[WAVE_PLAYER_CAP_DMA_BLOCKS * (WAVE_PLAYER_CAP_MAX_SAMPLES_TOTAL + 4063) / 4064];
    int16_t cap_blocks[WAVE_PLAYER_CAP_DMA_BLOCKS][WAVE_PLAYER_CAP_MAX_SAMPLES_TOTAL]
        __attribute__((aligned(BFLB_CACHE_LINE_SIZE)));
    QueueHandle_t cap_queue;
    volatile uint32_t cap_isr_block_idx;
    volatile uint32_t cap_block_bytes;
    volatile uint32_t cap_samples_per_ch;
    volatile uint32_t cap_isr_seq;
    volatile uint32_t cap_epoch;
    uint64_t cap_total_samples;
#if WAVE_PLAYER_ENABLE_REC_RB
    volatile uint32_t rec_write;
    volatile bool rec_filled;
    uint32_t rec_capacity;
    uint32_t rec_sample_rate_hz;
    uint8_t rec_channels;
#endif
    volatile bool rec_enable;
    volatile bool rec_path_enabled;
    volatile bool rec_stop;
    uint32_t rec_duration_ms;
    uint64_t rec_received_samples;
    bool rec_discontinuous;
    TaskHandle_t cap_task;
    wave_player_capture_layout_t capture_layout;
    wave_player_rec_cb_t rec_cb;
    void *rec_cb_user_data;
    volatile bool rec_callback_active;
    wave_player_rec_stop_cb_t rec_stop_cb;
    void *rec_stop_cb_user_data;
#endif
} wave_player_ctx_t;

#if WAVE_PLAYER_DIAG
typedef struct {
    volatile uint32_t tx_isr_cnt;
    volatile uint32_t tx_sem_take_cnt;
    volatile uint32_t tx_fill_cnt;
    volatile uint32_t tx_isr_sem_gap_max;
    volatile bool tx_source_data_seen;
    volatile uint32_t tx_refill_miss_cnt;
    volatile uint32_t tx_refill_isr_delta_max;
    volatile uint32_t tx_rb_under_cnt;
    volatile uint32_t tx_rb_under_bytes;
    volatile uint32_t tx_resample_pad_cnt;
    volatile uint32_t tx_resample_pad_bytes;
    volatile uint32_t tx_hw_fifo_under_cnt;
    volatile uint32_t tx_hw_fifo_over_cnt;
    volatile uint32_t tx_hw_fault_last;
    volatile uint32_t rx_isr_cnt;
    volatile uint32_t rx_q_send_ok;
    volatile uint32_t rx_q_send_fail;
    volatile uint32_t rx_q_depth_max;
    volatile uint32_t rx_msg_lag_max;
    volatile uint32_t rx_msg_overrun_risk_cnt;
} wave_player_diag_t;
#endif

extern wave_player_ctx_t bsp_audio_engine;
#if WAVE_PLAYER_DIAG
extern wave_player_diag_t g_wave_diag;
#define WAVE_PLAYER_DIAG_TX_ISR()                                                \
    do {                                                                         \
        g_wave_diag.tx_isr_cnt++;                                                \
        {                                                                        \
            uint32_t gap = g_wave_diag.tx_isr_cnt - g_wave_diag.tx_sem_take_cnt; \
            if (gap > g_wave_diag.tx_isr_sem_gap_max) {                          \
                g_wave_diag.tx_isr_sem_gap_max = gap;                            \
            }                                                                    \
        }                                                                        \
    } while (0)
#define WAVE_PLAYER_DIAG_RX_ISR() \
    do {                          \
        g_wave_diag.rx_isr_cnt++; \
    } while (0)
#define WAVE_PLAYER_DIAG_RX_Q_OK(depth)                       \
    do {                                                      \
        g_wave_diag.rx_q_send_ok++;                           \
        if ((uint32_t)(depth) > g_wave_diag.rx_q_depth_max) { \
            g_wave_diag.rx_q_depth_max = (uint32_t)(depth);   \
        }                                                     \
    } while (0)
#define WAVE_PLAYER_DIAG_RX_Q_FAIL()  \
    do {                              \
        g_wave_diag.rx_q_send_fail++; \
    } while (0)
#define WAVE_PLAYER_DIAG_SET_HW_FAULT_LAST(status) \
    do {                                           \
        g_wave_diag.tx_hw_fault_last = (status);   \
    } while (0)
#define WAVE_PLAYER_DIAG_CLEAR_HW_FAULT_LAST() \
    do {                                       \
        g_wave_diag.tx_hw_fault_last = 0U;     \
    } while (0)
#else
#define WAVE_PLAYER_DIAG_TX_ISR() \
    do {                          \
    } while (0)
#define WAVE_PLAYER_DIAG_RX_ISR() \
    do {                          \
    } while (0)
#define WAVE_PLAYER_DIAG_RX_Q_OK(depth) \
    do {                                \
        (void)(depth);                  \
    } while (0)
#define WAVE_PLAYER_DIAG_RX_Q_FAIL() \
    do {                             \
    } while (0)
#define WAVE_PLAYER_DIAG_SET_HW_FAULT_LAST(status) \
    do {                                           \
    } while (0)
#define WAVE_PLAYER_DIAG_CLEAR_HW_FAULT_LAST() \
    do {                                       \
    } while (0)
#endif

#define WAVE_PLAYER_TX_DONE_NOTIFY_BIT (1UL << 0)

uint8_t wave_player_default_playback_channels(void);
uint8_t wave_player_default_capture_channels(void);
const char *wave_player_backend_name(wave_player_backend_t backend);
void audio_io_pause(void);
int audio_io_resume(bool sync_controls);
void audio_io_stop(void);
void wave_player_tx_reset(unsigned primed);
int16_t *wave_player_tx_queue_buffer(unsigned slot);
int16_t *wave_player_tx_queue_acquire(void);
bool wave_player_tx_queue_submit(uint32_t epoch);
bool wave_player_tx_drain_pending(void);
int wave_player_config_internal(uint32_t samplerate_hz, uint32_t tx_block_bytes, uint32_t rx_block_bytes,
                                uint8_t channels);

#if WAVE_PLAYER_DIAG
void wave_player_diag_reset(void);
#else
static inline void wave_player_diag_reset(void)
{
}
#endif

/* PCM owns the RTOS workers in both frontend configurations. */
#define g_audio bsp_audio_engine
extern wave_player_playback_frame_cb_t playback_frame_cb;
extern void *playback_frame_user_data;
extern volatile uint32_t playback_flush_epoch;
int audio_pcm_start_task(void);
int audio_pcm_stop_task(uint32_t timeout_ms);
void audio_pcm_playback_task(void *arg);
void pcm_fill_pcm_block(int16_t *dst, const int16_t *src, uint32_t src_bytes, uint32_t src_channels,
                        uint32_t dst_channels, uint32_t dst_block_bytes);
#if WAVE_PLAYER_ENABLE_REC
void audio_cap_proc(void *arg);
#if WAVE_PLAYER_ENABLE_REC_RB
extern int16_t g_rec_pcm[WAVE_PLAYER_REC_MAX_SAMPLES];
#endif
#endif

#if WAVE_PLAYER_DIAG
#define WAVE_PLAYER_DIAG_RESET_TX_SOURCE_SEEN()  \
    do {                                         \
        g_wave_diag.tx_source_data_seen = false; \
    } while (0)
#define WAVE_PLAYER_DIAG_NOTE_TX_SOURCE_WRITE(wrote) \
    do {                                             \
        if ((wrote) > 0U) {                          \
            g_wave_diag.tx_source_data_seen = true;  \
        }                                            \
    } while (0)
#define WAVE_PLAYER_DIAG_NOTE_RX_LAG(lag)                    \
    do {                                                     \
        if ((lag) > g_wave_diag.rx_msg_lag_max) {            \
            g_wave_diag.rx_msg_lag_max = (lag);              \
        }                                                    \
        if ((lag) >= (uint32_t)WAVE_PLAYER_CAP_DMA_BLOCKS) { \
            g_wave_diag.rx_msg_overrun_risk_cnt++;           \
        }                                                    \
    } while (0)
#else
#define WAVE_PLAYER_DIAG_RESET_TX_SOURCE_SEEN() \
    do {                                        \
    } while (0)
#define WAVE_PLAYER_DIAG_NOTE_TX_SOURCE_WRITE(wrote) \
    do {                                             \
        (void)(wrote);                               \
    } while (0)
#define WAVE_PLAYER_DIAG_NOTE_RX_LAG(lag) \
    do {                                  \
        (void)(lag);                      \
    } while (0)
#endif

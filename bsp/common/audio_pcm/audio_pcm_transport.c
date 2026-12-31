/* SPDX-License-Identifier: Apache-2.0 */
/* I2S and built-in audio transport shared by the legacy and PCM front ends. */
#include "audio_pcm_transport.h"
#include "bflb_i2s.h"
#include "bflb_peri.h"
#include "bflb_reset.h"
#include "bflb_i2c.h"
#include "bflb_gpio.h"
#include "bflb_clock.h"
#include "dma_mgr.h"
#include "bflb_audac.h"
#include "bflb_auadc.h"
#include "bflb_l1c.h"
#include "bflb_mtimer.h"
#include "audio_codec.h"
#include "board.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <errno.h>
#include <limits.h>
#include <math.h>

wave_player_ctx_t bsp_audio_engine = {
    .i2s_dev = NULL,
    .i2c_dev = NULL,
    .audac_dev = NULL,
    .auadc_dev = NULL,
    .dma_ch_tx = NULL,
    .dma_ch_rx = NULL,
    .src_hz = 0,
    .out_hz = 0,
    .cap_hz = 0,
    .src_channels = 0,
    .out_channels = 0,
    .cap_channels = 0,
    .tx_block_bytes = 0,
    .logical_tx_block_bytes = 0,
    .rx_block_bytes = 0,
    .tx_slot_count = 0,
    .tx_slot_word_bytes = 0,
    .playback_backend = WAVE_PLAYER_BACKEND_AUTO,
    .capture_backend = WAVE_PLAYER_BACKEND_AUTO,
    .io_started = false,
    .sem_tx_dma_done = NULL,
    .sem_wave_rb_space = NULL,
    .stop = false,
    .paused = false,
    .wave_task = NULL,
    .wave_src_task = NULL,
#if WAVE_PLAYER_ENABLE_REC
    .sem_rx_dma_done = NULL,
    .cap_queue = NULL,
    .cap_isr_block_idx = 0,
    .cap_block_bytes = 0,
    .cap_samples_per_ch = 0,
    .cap_isr_seq = 0,
#if WAVE_PLAYER_ENABLE_REC_RB
    .rec_write = 0,
    .rec_filled = false,
#endif
    .rec_enable = false,
    .rec_path_enabled = false,
    .rec_stop = false,
    .cap_task = NULL,
    .rec_cb = NULL,
    .rec_cb_user_data = NULL,
#endif
};

#if WAVE_PLAYER_DIAG
wave_player_diag_t g_wave_diag = { 0 };
#endif

static void sem_drain(SemaphoreHandle_t sem)
{
    if (sem == NULL) {
        return;
    }
    while (xSemaphoreTake(sem, 0) == pdTRUE) {}
}

static inline uint8_t audio_channel_mode_from_count(uint8_t channels)
{
#if WAVE_PLAYER_I2S_DSP_MODE
    switch (channels) {
        case 1U:
            return I2S_CHANNEL_MODE_NUM_1;
        case 3U:
            return I2S_CHANNEL_MODE_NUM_3;
        case 4U:
            return I2S_CHANNEL_MODE_NUM_4;
        case 6U:
            return I2S_CHANNEL_MODE_NUM_6;
        case 2U:
        default:
            return I2S_CHANNEL_MODE_NUM_2;
    }
#else
    return (channels <= 1U) ? I2S_CHANNEL_MODE_NUM_1 : I2S_CHANNEL_MODE_NUM_2;
#endif
}

static inline uint8_t audio_channel_count_clamp(uint8_t channels)
{
    if (channels == 0U) {
        return 1U;
    }
#if WAVE_PLAYER_I2S_DSP_MODE
    if (channels == 3U || channels == 4U || channels == 6U) {
        return channels;
    }
#endif
    if (channels > 2U) {
        return 2U;
    }
    return channels;
}

#if WAVE_PLAYER_ENABLE_REC
static bool audio_sample_rate_is_44k1_family(uint32_t sample_rate_hz)
{
    switch (sample_rate_hz) {
        case 11025U:
        case 22050U:
        case 44100U:
            return true;
        default:
            return false;
    }
}

static bool audio_sample_rate_share_pll_family(uint32_t a_hz, uint32_t b_hz)
{
    return audio_sample_rate_is_44k1_family(a_hz) == audio_sample_rate_is_44k1_family(b_hz);
}
#endif

uint8_t wave_player_default_playback_channels(void)
{
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC) {
        return 1U;
    }

    return audio_channel_count_clamp((uint8_t)WAVE_PLAYER_OUT_CHANNELS);
}

uint8_t wave_player_default_capture_channels(void)
{
    if (bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_BL_CODEC) {
        return 1U;
    }

#if WAVE_PLAYER_ENABLE_REC
    if (bsp_audio_engine.cap_codec.type == AUDIO_CODEC_TYPE_JY6316) {
        return 4U;
    }
    if (bsp_audio_engine.cap_codec.type == AUDIO_CODEC_TYPE_JY6416) {
        return 6U;
    }
    return audio_channel_count_clamp((uint8_t)WAVE_PLAYER_REC_CHANNELS);
#else
    return 2U;
#endif
}

static uint8_t wave_player_i2s_tx_slot_count(uint8_t i2s_channels, uint8_t out_channels, audio_codec_type_t codec_type)
{
#if WAVE_PLAYER_I2S_DSP_MODE
    /* The DAC clocks from the full DSP frame, even for playback only. */
    if (codec_type == AUDIO_CODEC_TYPE_JY6316 || codec_type == AUDIO_CODEC_TYPE_JY6416) {
        uint8_t required = codec_type == AUDIO_CODEC_TYPE_JY6416 ? 6U : 4U;
#if WAVE_PLAYER_I2S_TX_SLOTS > 0U
        if (WAVE_PLAYER_I2S_TX_SLOTS != required) {
            return 0U;
        }
#endif
        return (i2s_channels <= required && out_channels <= required) ? required : 0U;
    }
#if (WAVE_PLAYER_I2S_TX_SLOTS > 0U)
    uint8_t slots = audio_channel_count_clamp((uint8_t)WAVE_PLAYER_I2S_TX_SLOTS);
    (void)i2s_channels;
#else
    uint8_t slots = audio_channel_count_clamp(i2s_channels);
#endif
    if (slots < out_channels) {
        slots = out_channels;
    }
    return slots;
#else
    (void)i2s_channels;
    (void)codec_type;
    return out_channels;
#endif
}

static uint8_t wave_player_i2s_tx_slot_word_bytes(void)
{
    return (uint8_t)sizeof(int16_t);
}

static void audio_fill_i2s_cfg(struct bflb_i2s_config_s *cfg, uint32_t samplerate_hz, uint8_t channels)
{
    if (cfg == NULL) {
        return;
    }
    channels = audio_channel_count_clamp(channels);

#if WAVE_PLAYER_I2S_DSP_MODE
    *cfg = (struct bflb_i2s_config_s){
        .bclk_freq_hz = samplerate_hz * 16U * (uint32_t)channels,
        .role = I2S_ROLE_MASTER,
        .format_mode = I2S_MODE_DSP_SHORT_FRAME_SYNC,
        .channel_mode = audio_channel_mode_from_count(channels),
        .frame_width = I2S_SLOT_WIDTH_16,
        .data_width = I2S_SLOT_WIDTH_16,
        .fs_offset_cycle = 1,
        .tx_fifo_threshold = 0,
        .rx_fifo_threshold = 0,
    };
#else
    *cfg = (struct bflb_i2s_config_s){
        .bclk_freq_hz = samplerate_hz * 32U * (uint32_t)channels,
        .role = I2S_ROLE_MASTER,
        .format_mode = I2S_MODE_LEFT_JUSTIFIED,
        .channel_mode = audio_channel_mode_from_count(channels),
        .frame_width = I2S_SLOT_WIDTH_32,
        .data_width = I2S_SLOT_WIDTH_16,
        .fs_offset_cycle = 1,
        .tx_fifo_threshold = 0,
        .rx_fifo_threshold = 0,
    };
#endif
}

static void audio_fill_dma_tx_cfg(struct bflb_dma_channel_config_s *cfg)
{
    if (cfg == NULL) {
        return;
    }
    *cfg = (struct bflb_dma_channel_config_s){
        .direction = DMA_MEMORY_TO_PERIPH,
        .src_req = DMA_REQUEST_NONE,
        .dst_req = bsp_audio_engine.dma_tx_info.request_id,
        .src_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .src_burst_count = DMA_BURST_INCR1,
        .dst_burst_count = DMA_BURST_INCR1,
#if WAVE_PLAYER_I2S_DSP_MODE
        .src_width = DMA_DATA_WIDTH_16BIT,
        .dst_width = DMA_DATA_WIDTH_16BIT,
#else
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
#endif
    };
}

#if WAVE_PLAYER_ENABLE_REC
static void audio_fill_dma_rx_cfg(struct bflb_dma_channel_config_s *cfg)
{
    if (cfg == NULL) {
        return;
    }
    *cfg = (struct bflb_dma_channel_config_s){
        .direction = DMA_PERIPH_TO_MEMORY,
        .src_req = bsp_audio_engine.dma_rx_info.request_id,
        .dst_req = DMA_REQUEST_NONE,
        .src_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .src_burst_count = DMA_BURST_INCR1,
        .dst_burst_count = DMA_BURST_INCR1,
#if WAVE_PLAYER_I2S_DSP_MODE
        .src_width = DMA_DATA_WIDTH_16BIT,
        .dst_width = DMA_DATA_WIDTH_16BIT,
#else
        .src_width = DMA_DATA_WIDTH_32BIT,
        .dst_width = DMA_DATA_WIDTH_32BIT,
#endif
    };
}
#endif

static void audio_fill_dma_bl_tx_cfg(struct bflb_dma_channel_config_s *cfg)
{
    if (cfg == NULL) {
        return;
    }
    *cfg = (struct bflb_dma_channel_config_s){
        .direction = DMA_MEMORY_TO_PERIPH,
        .src_req = DMA_REQUEST_NONE,
        .dst_req = bsp_audio_engine.dma_tx_info.request_id,
        .src_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .src_burst_count = DMA_BURST_INCR4,
        .dst_burst_count = DMA_BURST_INCR4,
        .src_width = DMA_DATA_WIDTH_16BIT,
        .dst_width = DMA_DATA_WIDTH_16BIT,
    };
}

#if WAVE_PLAYER_ENABLE_REC
static void audio_fill_dma_bl_rx_cfg(struct bflb_dma_channel_config_s *cfg)
{
    if (cfg == NULL) {
        return;
    }
    *cfg = (struct bflb_dma_channel_config_s){
        .direction = DMA_PERIPH_TO_MEMORY,
        .src_req = bsp_audio_engine.dma_rx_info.request_id,
        .dst_req = DMA_REQUEST_NONE,
        .src_addr_inc = DMA_ADDR_INCREMENT_DISABLE,
        .dst_addr_inc = DMA_ADDR_INCREMENT_ENABLE,
        .src_burst_count = DMA_BURST_INCR4,
        .dst_burst_count = DMA_BURST_INCR4,
        .src_width = DMA_DATA_WIDTH_16BIT,
        .dst_width = DMA_DATA_WIDTH_16BIT,
    };
}
#endif

const char *wave_player_backend_name(wave_player_backend_t backend)
{
    switch (backend) {
        case WAVE_PLAYER_BACKEND_I2S_CODEC:
            return "i2s";
        case WAVE_PLAYER_BACKEND_BL_CODEC:
            return "bl";
        default:
            return "auto";
    }
}

static void dma_ch_tx_isr(void *arg)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    (void)arg;
    bsp_audio_engine.tx_dma_completions++;
#if defined(CONFIG_BSP_AUDIO_PCM)
    bsp_audio_engine.tx_total_samples += bsp_audio_engine.tx_period_samples;
#endif
    WAVE_PLAYER_DIAG_TX_ISR();
    if (bsp_audio_engine.wave_task != NULL) {
        (void)xTaskNotifyFromISR(bsp_audio_engine.wave_task, WAVE_PLAYER_TX_DONE_NOTIFY_BIT, eSetBits,
                                 &xHigherPriorityTaskWoken);
    }
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

#if WAVE_PLAYER_ENABLE_REC
static bool wave_capture_enable_requested(void)
{
    return bsp_audio_engine.rec_enable;
}

static void dma_ch_rx_isr(void *arg)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    (void)arg;
    WAVE_PLAYER_DIAG_RX_ISR();

    if (bsp_audio_engine.cap_queue != NULL && bsp_audio_engine.cap_block_bytes != 0 &&
        bsp_audio_engine.cap_samples_per_ch != 0 && bsp_audio_engine.cap_hz > 0) {
        uint32_t seq = bsp_audio_engine.cap_isr_seq + 1U;
        bsp_audio_engine.cap_isr_seq = seq;
        uint32_t blk = bsp_audio_engine.cap_isr_block_idx;
        cap_msg_t msg = {
            .block_idx = blk,
            .nbytes = bsp_audio_engine.cap_block_bytes,
            .hz = (uint32_t)bsp_audio_engine.cap_hz,
            .samples_per_ch = bsp_audio_engine.cap_samples_per_ch,
            .channels = bsp_audio_engine.cap_channels,
            .seq = seq,
            .epoch = bsp_audio_engine.cap_epoch,
            .first_sample_index = bsp_audio_engine.cap_total_samples,
        };
        bsp_audio_engine.cap_total_samples += bsp_audio_engine.cap_samples_per_ch;
        if (!wave_capture_enable_requested()) {
            /* The physical full-duplex clock may be retained by playback.
             * Keep ring position and sequence accurate without publishing PCM. */
        } else if (xQueueSendFromISR(bsp_audio_engine.cap_queue, &msg, &xHigherPriorityTaskWoken) == pdTRUE) {
            {
                UBaseType_t depth = uxQueueMessagesWaitingFromISR(bsp_audio_engine.cap_queue);
                WAVE_PLAYER_DIAG_RX_Q_OK(depth);
            }
        } else {
            WAVE_PLAYER_DIAG_RX_Q_FAIL();
        }
        blk++;
        if (blk >= WAVE_PLAYER_CAP_DMA_BLOCKS) {
            blk = 0U;
        }
        bsp_audio_engine.cap_isr_block_idx = blk;
    }
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}
#endif

static void audio_i2s_update_data_enable(bool tx_enable, bool rx_enable)
{
    if (bsp_audio_engine.i2s_dev == NULL) {
        return;
    }

    uint32_t disable_control = 0U;
    uint32_t enable_control = 0U;

    if (!tx_enable) {
        disable_control |= I2S_ARG_CMD_TX;
    }
    if (!rx_enable) {
        disable_control |= I2S_ARG_CMD_RX;
    }
    if (!tx_enable && !rx_enable) {
        disable_control |= I2S_ARG_CMD_MASTER;
    }

    if (disable_control) {
        bflb_i2s_feature_control(bsp_audio_engine.i2s_dev, I2S_CMD_DISABLE_CONTROL, disable_control);
    }

    if (tx_enable || rx_enable) {
        enable_control |= I2S_ARG_CMD_MASTER;
        if (tx_enable) {
            enable_control |= I2S_ARG_CMD_TX;
        }
        if (rx_enable) {
            enable_control |= I2S_ARG_CMD_RX;
        }

        bflb_i2s_feature_control(bsp_audio_engine.i2s_dev, I2S_CMD_ENABLE_CONTROL, enable_control);
    }
}

static void audio_transport_stop(void)
{
    if ((bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC ||
         bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC) &&
        bsp_audio_engine.i2s_dev != NULL) {
        audio_i2s_update_data_enable(false, false);
        bflb_i2s_link_txdma(bsp_audio_engine.i2s_dev, false);
        bflb_i2s_link_rxdma(bsp_audio_engine.i2s_dev, false);
    }

#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC && bsp_audio_engine.audac_dev != NULL) {
        (void)bflb_audac_feature_control(bsp_audio_engine.audac_dev, AUDAC_CMD_PLAY_STOP, 0);
        (void)bflb_audac_link_rxdma(bsp_audio_engine.audac_dev, false);
    }
#endif

#if WAVE_PLAYER_ENABLE_REC
#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_BL_CODEC && bsp_audio_engine.auadc_dev != NULL) {
        (void)bflb_auadc_feature_control(bsp_audio_engine.auadc_dev, AUADC_CMD_RECORD_STOP, 0);
        (void)bflb_auadc_link_rxdma(bsp_audio_engine.auadc_dev, false);
    }
#endif
#endif

    if (bsp_audio_engine.dma_ch_tx != NULL) {
        bflb_dma_channel_stop(bsp_audio_engine.dma_ch_tx);
    }
    if (bsp_audio_engine.dma_ch_rx != NULL) {
        bflb_dma_channel_stop(bsp_audio_engine.dma_ch_rx);
    }
    WAVE_PLAYER_DIAG_CLEAR_HW_FAULT_LAST();
    bsp_audio_engine.io_started = false;
}

void audio_io_pause(void)
{
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC) {
        bool keep_rx = false;
#if WAVE_PLAYER_ENABLE_REC
        keep_rx = bsp_audio_engine.rec_path_enabled &&
                  bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC &&
                  bsp_audio_engine.rx_block_bytes > 0U;
#endif
        audio_i2s_update_data_enable(false, keep_rx);
        return;
    }

#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC && bsp_audio_engine.audac_dev != NULL) {
        (void)bflb_audac_feature_control(bsp_audio_engine.audac_dev, AUDAC_CMD_PLAY_STOP, 0);
    }
#endif
}

int audio_io_resume(bool sync_controls)
{
    bool enable_tx = (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC);
    bool enable_rx = false;
#if WAVE_PLAYER_ENABLE_REC
    enable_rx = bsp_audio_engine.rec_path_enabled &&
                bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC &&
                bsp_audio_engine.rx_block_bytes > 0U;
#endif
    if (enable_tx || enable_rx) {
        audio_i2s_update_data_enable(enable_tx, enable_rx);
        if (sync_controls && enable_tx && bsp_audio_engine.play_codec.drv != NULL &&
            audio_codec_sync_playback_controls(&bsp_audio_engine.play_codec) != 0) {
            audio_i2s_update_data_enable(false, enable_rx);
            printf("wave_player: playback codec control sync failed\r\n");
            return -EIO;
        }
    }

#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC && bsp_audio_engine.audac_dev != NULL) {
        (void)bflb_audac_feature_control(bsp_audio_engine.audac_dev, AUDAC_CMD_PLAY_START, 0);
        WAVE_PLAYER_DIAG_SET_HW_FAULT_LAST(((uint32_t)bflb_audac_get_intstatus(bsp_audio_engine.audac_dev)) &
                                           (AUDAC_INTSTS_FIFO_UNDER | AUDAC_INTSTS_FIFO_OVER));
    }
#endif
    return 0;
}

void audio_io_stop(void)
{
    audio_transport_stop();
#if WAVE_PLAYER_ENABLE_REC
    taskENTER_CRITICAL();
    bool was_capturing = bsp_audio_engine.rec_path_enabled;
    ++bsp_audio_engine.cap_epoch;
    bsp_audio_engine.cap_block_bytes = 0;
    bsp_audio_engine.cap_samples_per_ch = 0;
    bsp_audio_engine.rec_path_enabled = false;
    wave_player_rec_stop_cb_t callback = bsp_audio_engine.rec_stop_cb;
    void *callback_context = bsp_audio_engine.rec_stop_cb_user_data;
    taskEXIT_CRITICAL();
    if (was_capturing && callback != NULL) {
        /* No old frame may enter after the recording file is finalized. */
        while (bsp_audio_engine.rec_callback_active) {
            vTaskDelay(1);
        }
        callback(callback_context);
    }
#endif
}

#if WAVE_PLAYER_ENABLE_REC && !defined(CONFIG_BSP_AUDIO_PCM)
__attribute__((weak)) void wave_player_rec_prepare(uint32_t sample_rate_hz, uint8_t channels)
{
    (void)sample_rate_hz;
    (void)channels;
}
#endif

static unsigned tx_queue_index(unsigned offset)
{
    return (bsp_audio_engine.tx_head + offset) % WAVE_PLAYER_TX_QUEUE_BLOCKS;
}

int16_t *wave_player_tx_queue_buffer(unsigned slot)
{
    int16_t *buffers[] = { bsp_audio_engine.pcm_ping, bsp_audio_engine.pcm_pong, bsp_audio_engine.pcm_spare };
    return buffers[slot];
}

static struct bflb_dma_channel_lli_pool_s *tx_lli(unsigned slot)
{
    return &bsp_audio_engine.tx_llipool[slot * (bsp_audio_engine.tx_lli_count / WAVE_PLAYER_TX_TRANSFERS)];
}

static void tx_link(unsigned from, unsigned to)
{
    struct bflb_dma_channel_lli_pool_s *tail = tx_lli(from + 1U) - 1;
    tail->nextlli = (uint32_t)(uintptr_t)tx_lli(to);
    bflb_l1c_dcache_clean_range(tail, sizeof(*tail));
}

/* Load a saved descriptor with TX DMA stopped. */
void wave_player_tx_reset(unsigned primed)
{
    for (unsigned i = 0; i < WAVE_PLAYER_TX_QUEUE_BLOCKS; ++i) {
        unsigned zero = WAVE_PLAYER_TX_QUEUE_BLOCKS + i;
        tx_link(zero, zero);
        tx_link(i, i + 1U < primed ? i + 1U : zero);
    }
    bsp_audio_engine.tx_head = 0;
    bsp_audio_engine.tx_ready = primed;
    bsp_audio_engine.tx_submitted = primed;
    bsp_audio_engine.tx_queue_epoch = playback_flush_epoch;
    unsigned first = primed ? 0U : WAVE_PLAYER_TX_TRANSFERS - 1U;
    bflb_dma_feature_control(bsp_audio_engine.dma_ch_tx, DMA_CMD_SET_LLI_CONFIG, (uintptr_t)tx_lli(first));
}

static int wave_player_config_tx_chain(uint32_t block_bytes)
{
    struct bflb_dma_channel_lli_transfer_s transfers[WAVE_PLAYER_TX_TRANSFERS];
    for (unsigned i = 0; i < WAVE_PLAYER_TX_QUEUE_BLOCKS; ++i) {
        transfers[i] = (struct bflb_dma_channel_lli_transfer_s){
            .src_addr = (uint32_t)(uintptr_t)wave_player_tx_queue_buffer(i),
            .dst_addr = bsp_audio_engine.dma_tx_info.fifo_addr,
            .nbytes = block_bytes,
        };
        unsigned zero = WAVE_PLAYER_TX_QUEUE_BLOCKS + i;
        transfers[zero] = transfers[i];
        transfers[zero].src_addr = (uint32_t)(uintptr_t)&bsp_audio_engine.tx_zero_words[i];
    }
    struct bflb_dma_channel_lli_pool_s *pool = bsp_audio_engine.tx_llipool;
    int used = bflb_dma_channel_lli_reload(bsp_audio_engine.dma_ch_tx, pool, WAVE_PLAYER_TX_LLI_COUNT, transfers,
                                           WAVE_PLAYER_TX_TRANSFERS);
    if (used <= 0 || (unsigned)used % WAVE_PLAYER_TX_TRANSFERS != 0) {
        return used < 0 ? used : -EIO;
    }
    bsp_audio_engine.tx_lli_count = (unsigned)used;
    for (unsigned zero = WAVE_PLAYER_TX_QUEUE_BLOCKS; zero < WAVE_PLAYER_TX_TRANSFERS; ++zero) {
        for (struct bflb_dma_channel_lli_pool_s *node = tx_lli(zero); node < tx_lli(zero + 1U); ++node) {
            node->src_addr = transfers[zero].src_addr;
            node->control.bits.SI = 0;
        }
    }
    bflb_l1c_dcache_clean_range(tx_lli(WAVE_PLAYER_TX_QUEUE_BLOCKS), (unsigned)used / 2U * sizeof(*pool));
    bflb_l1c_dcache_clean_range(bsp_audio_engine.tx_zero_words, sizeof(bsp_audio_engine.tx_zero_words));
    wave_player_tx_reset(0);
    return 0;
}

static unsigned tx_active_slot(void)
{
    uint32_t source = (uint32_t)bflb_dma_feature_control(bsp_audio_engine.dma_ch_tx, DMA_CMD_GET_LLI_SRCADDR, 0);
    for (unsigned i = 0; i < WAVE_PLAYER_TX_QUEUE_BLOCKS; ++i) {
        uint32_t base = (uint32_t)(uintptr_t)wave_player_tx_queue_buffer(i);
        if (source - base < bsp_audio_engine.tx_block_bytes) {
            return i;
        }
        if (source == (uint32_t)(uintptr_t)&bsp_audio_engine.tx_zero_words[i]) {
            return WAVE_PLAYER_TX_QUEUE_BLOCKS + i;
        }
    }
    return WAVE_PLAYER_TX_TRANSFERS;
}

static bool tx_zero_loop(unsigned slot)
{
    return slot >= WAVE_PLAYER_TX_QUEUE_BLOCKS && slot < WAVE_PLAYER_TX_TRANSFERS &&
           (tx_lli(slot + 1U) - 1)->nextlli == (uint32_t)(uintptr_t)tx_lli(slot);
}

static unsigned tx_queue_offset(unsigned slot)
{
    return (slot + WAVE_PLAYER_TX_QUEUE_BLOCKS - bsp_audio_engine.tx_head) % WAVE_PLAYER_TX_QUEUE_BLOCKS;
}

/* A zero loop identifies the last played PCM block. If DMA loaded its
 * descriptor before the append, any later blocks are still ready to play. */
static void tx_queue_reclaim(unsigned active)
{
    bool idle = tx_zero_loop(active);
    unsigned completed = tx_queue_offset(active) + idle;
    if (idle ? completed > bsp_audio_engine.tx_submitted :
               active >= WAVE_PLAYER_TX_QUEUE_BLOCKS || completed >= bsp_audio_engine.tx_submitted) {
        return;
    }
    if (idle) {
        if (completed < bsp_audio_engine.tx_submitted) {
            bsp_audio_engine.drain_fence_valid = false;
        }
#if WAVE_PLAYER_DIAG
        if (!bsp_audio_engine.playback_eos && !bsp_audio_engine.stop) {
            ++g_wave_diag.tx_refill_miss_cnt;
        }
#endif
    }
    bsp_audio_engine.tx_head = tx_queue_index(completed);
    bsp_audio_engine.tx_ready -= completed;
    bsp_audio_engine.tx_submitted = idle ? 0U : bsp_audio_engine.tx_submitted - completed;
}

static void tx_queue_publish(void)
{
    unsigned active = tx_active_slot();
    tx_queue_reclaim(active);
    uint32_t epoch = playback_flush_epoch;
    if (bsp_audio_engine.tx_queue_epoch != epoch) {
        bsp_audio_engine.tx_ready = bsp_audio_engine.tx_submitted;
        bsp_audio_engine.tx_queue_epoch = epoch;
    }
    unsigned ready = bsp_audio_engine.tx_ready;
    unsigned submitted = bsp_audio_engine.tx_submitted;
    if (ready == submitted) {
        return;
    }

    unsigned previous;
    if (submitted != 0U && active < WAVE_PLAYER_TX_QUEUE_BLOCKS) {
        previous = tx_queue_index(submitted - 1U);
    } else if (submitted == 0U && tx_zero_loop(active) && (ready >= 2U || bsp_audio_engine.playback_eos)) {
        previous = active;
        /* Keep the current zero loop until DMA leaves it. Its PCM slot is
         * last in queue order, so publish at most the other two slots. */
        if (ready == WAVE_PLAYER_TX_QUEUE_BLOCKS) {
            --ready;
        }
    } else {
        return;
    }

    for (unsigned i = submitted; i < ready; ++i) {
        unsigned block = tx_queue_index(i);
        unsigned zero = WAVE_PLAYER_TX_QUEUE_BLOCKS + block;
        tx_link(zero, zero);
        tx_link(block, i + 1U < ready ? tx_queue_index(i + 1U) : zero);
    }
    /* PCM and the new tail are clean before DMA can follow this link. */
    if (epoch == playback_flush_epoch && !bsp_audio_engine.stop) {
        tx_link(previous, tx_queue_index(submitted));
        bsp_audio_engine.tx_submitted = ready;
    }
}

int16_t *wave_player_tx_queue_acquire(void)
{
    taskENTER_CRITICAL();
    tx_queue_publish();
    unsigned ready = bsp_audio_engine.tx_ready;
    int16_t *buffer = ready < WAVE_PLAYER_TX_QUEUE_BLOCKS ? wave_player_tx_queue_buffer(tx_queue_index(ready)) : NULL;
    taskEXIT_CRITICAL();
    return buffer;
}

bool wave_player_tx_queue_submit(uint32_t epoch)
{
    taskENTER_CRITICAL();
    bool current = epoch == playback_flush_epoch && !bsp_audio_engine.stop;
    if (current) {
        ++bsp_audio_engine.tx_ready;
        tx_queue_publish();
    }
    bool submitted = current && bsp_audio_engine.tx_ready == bsp_audio_engine.tx_submitted;
    taskEXIT_CRITICAL();
    return submitted;
}

bool wave_player_tx_drain_pending(void)
{
    unsigned active = tx_active_slot();
    return tx_zero_loop(active) && tx_queue_offset(active) + 1U < bsp_audio_engine.tx_submitted;
}

int wave_player_config_internal(uint32_t samplerate_hz, uint32_t tx_block_bytes, uint32_t rx_block_bytes,
                                uint8_t channels)
{
    uint32_t source_hz = samplerate_hz;
    uint8_t src_channels = channels;
    uint8_t out_channels = wave_player_default_playback_channels();
    uint8_t cap_channels = wave_player_default_capture_channels();
    uint32_t out_hz = 0;
    uint32_t cap_hz = 0;
    const uint32_t sample_bytes = (uint32_t)sizeof(int16_t);
    const uint32_t requested_tx_block_bytes = tx_block_bytes;
    uint32_t tx_frame_bytes = 0;
    uint32_t tx_dma_frame_bytes = 0;
    uint32_t logical_tx_block_bytes = tx_block_bytes;
    uint32_t tx_samples_per_ch = 0;
    uint8_t i2s_channels = 0;
    uint8_t tx_slot_count = 0;
    uint8_t tx_slot_word_bytes = (uint8_t)sample_bytes;
    bool rec_path_enable = false;
    bool builtin_tx_block_adjusted = false;
#if WAVE_PLAYER_ENABLE_REC
    bool shared_i2s_rate_adjusted = false;
    bool shared_bl_rate_adjusted = false;
    bool mixed_backend_rate_adjusted = false;
    uint32_t shared_rate_old_cap_hz = 0U;
    uint32_t mixed_rate_old_cap_hz = 0U;
#endif

#if WAVE_PLAYER_ENABLE_REC
    rec_path_enable = wave_capture_enable_requested() || audio_pcm_capture_prepared();
    rx_block_bytes =
        rec_path_enable ? (WAVE_PLAYER_CAP_MAX_SAMPLES_PER_CH * (uint32_t)cap_channels * sample_bytes) : 0U;
#else
    rx_block_bytes = 0U;
#endif
    bool i2s_tx_enable = (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC);
    bool i2s_rx_enable = false;
#if WAVE_PLAYER_ENABLE_REC
    i2s_rx_enable = rec_path_enable && bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC &&
                    bsp_audio_engine.dma_ch_rx != NULL && rx_block_bytes > 0U;
#endif

    if (source_hz == 0U) {
        source_hz = 16000U;
    }
    if (src_channels == 0U) {
        src_channels = 1U;
    }
    if (src_channels > 2U) {
        src_channels = 2U;
    }
    out_channels = audio_channel_count_clamp(out_channels);
    cap_channels = audio_channel_count_clamp(cap_channels);

    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC) {
        uint32_t preferred_tx_block_bytes = (uint32_t)WAVE_PLAYER_OUT_SAMPLES * (uint32_t)out_channels * sample_bytes;
        if (preferred_tx_block_bytes != 0U && tx_block_bytes > preferred_tx_block_bytes) {
            tx_block_bytes = preferred_tx_block_bytes;
            builtin_tx_block_adjusted = true;
        }
    }
    logical_tx_block_bytes = tx_block_bytes;

#if (WAVE_PLAYER_FIX_SAMPLE_RATE > 0U)
    out_hz = (uint32_t)WAVE_PLAYER_FIX_SAMPLE_RATE;
#else
    out_hz = source_hz;
#endif
    cap_hz = source_hz;

#if WAVE_PLAYER_ENABLE_REC
    if (rec_path_enable && bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC &&
        bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC && cap_hz != out_hz) {
        shared_i2s_rate_adjusted = true;
        shared_rate_old_cap_hz = cap_hz;
        cap_hz = out_hz;
    }
    if (rec_path_enable && bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC &&
        bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_BL_CODEC && cap_hz != out_hz) {
        shared_bl_rate_adjusted = true;
        shared_rate_old_cap_hz = cap_hz;
        cap_hz = out_hz;
    }
    if (rec_path_enable && bsp_audio_engine.playback_backend != bsp_audio_engine.capture_backend && cap_hz != out_hz &&
        !audio_sample_rate_share_pll_family(cap_hz, out_hz)) {
        mixed_backend_rate_adjusted = true;
        mixed_rate_old_cap_hz = cap_hz;
        cap_hz = out_hz;
    }
#endif

#if (WAVE_PLAYER_FIX_SAMPLE_RATE > 0U) && !WAVE_PLAYER_ENABLE_RESAMPLE
    if (source_hz != out_hz) {
        printf("wave_player: fix sample rate(%u) requires resample for src_hz=%u\r\n", out_hz, source_hz);
        return -EINVAL;
    }
#endif

    i2s_channels = i2s_tx_enable ? out_channels : 0;
    if (i2s_rx_enable && cap_channels > i2s_channels) {
        i2s_channels = cap_channels;
    }
    audio_codec_type_t i2s_codec_type = AUDIO_CODEC_TYPE_UNKNOWN;
    if (i2s_tx_enable) {
        i2s_codec_type = bsp_audio_engine.play_codec.type;
    }
#if WAVE_PLAYER_ENABLE_REC
    else if (i2s_rx_enable) {
        i2s_codec_type = bsp_audio_engine.cap_codec.type;
    }
#endif
    if (i2s_codec_type == AUDIO_CODEC_TYPE_JY6316 || i2s_codec_type == AUDIO_CODEC_TYPE_JY6416) {
        i2s_channels = wave_player_i2s_tx_slot_count(i2s_channels, out_channels, i2s_codec_type);
        if (i2s_channels == 0U) {
            printf("wave_player: incompatible DSP bus slot count, configured=%u\r\n",
                   (unsigned)WAVE_PLAYER_I2S_TX_SLOTS);
            return -EINVAL;
        }
    }
    tx_slot_count = out_channels;
    tx_slot_word_bytes = (uint8_t)sample_bytes;
    if (i2s_tx_enable) {
        tx_slot_count = wave_player_i2s_tx_slot_count(i2s_channels, out_channels, i2s_codec_type);
        tx_slot_word_bytes = wave_player_i2s_tx_slot_word_bytes();
        if (tx_slot_count > i2s_channels) {
            i2s_channels = tx_slot_count;
        }
    }
    tx_frame_bytes = (uint32_t)out_channels * sample_bytes;
    if (logical_tx_block_bytes == 0U || (logical_tx_block_bytes % tx_frame_bytes) != 0U) {
        printf("wave_player: bad logical tx_block_bytes=%u, frame=%u\r\n", logical_tx_block_bytes, tx_frame_bytes);
        return -EINVAL;
    }
    tx_samples_per_ch = logical_tx_block_bytes / tx_frame_bytes;
    tx_dma_frame_bytes = (uint32_t)tx_slot_count * (uint32_t)tx_slot_word_bytes;
    tx_block_bytes = tx_samples_per_ch * tx_dma_frame_bytes;
    if (tx_dma_frame_bytes == 0U || tx_block_bytes == 0U || tx_block_bytes > WAVE_PLAYER_TX_PCM_BYTES_MAX) {
        printf("wave_player: bad tx_dma_block=%u, dma_frame=%u, max=%u\r\n", tx_block_bytes, tx_dma_frame_bytes,
               (unsigned)WAVE_PLAYER_TX_PCM_BYTES_MAX);
        return -EINVAL;
    }

    if (bsp_audio_engine.src_hz == source_hz && bsp_audio_engine.out_hz == out_hz &&
        bsp_audio_engine.src_channels == src_channels && bsp_audio_engine.out_channels == out_channels &&
        bsp_audio_engine.tx_block_bytes == tx_block_bytes &&
        bsp_audio_engine.logical_tx_block_bytes == logical_tx_block_bytes &&
        bsp_audio_engine.rx_block_bytes == rx_block_bytes && bsp_audio_engine.cap_hz == cap_hz &&
        bsp_audio_engine.cap_channels == cap_channels && bsp_audio_engine.tx_slot_count == tx_slot_count &&
        bsp_audio_engine.tx_slot_word_bytes == tx_slot_word_bytes &&
#if WAVE_PLAYER_ENABLE_REC
        bsp_audio_engine.rec_path_enabled == rec_path_enable &&
#endif
        bsp_audio_engine.io_started) {
        return 0;
    }

#if WAVE_PLAYER_ENABLE_REC
    if (shared_i2s_rate_adjusted) {
        printf("[AUDIO][WARN] shared i2s playback/capture aligns cap_hz %u->%u\r\n", shared_rate_old_cap_hz, cap_hz);
    }
    if (shared_bl_rate_adjusted) {
        printf("[AUDIO][WARN] shared builtin playback/capture aligns cap_hz %u->%u to avoid reconfig jitter\r\n",
               shared_rate_old_cap_hz, cap_hz);
    }
    if (mixed_backend_rate_adjusted) {
        printf("[AUDIO][WARN] mixed %s/%s playback/capture aligns cap_hz %u->%u to share audio pll family\r\n",
               wave_player_backend_name(bsp_audio_engine.playback_backend),
               wave_player_backend_name(bsp_audio_engine.capture_backend), mixed_rate_old_cap_hz, cap_hz);
    }
#endif
    if (builtin_tx_block_adjusted) {
        uint32_t req_samples_per_ch = requested_tx_block_bytes / tx_frame_bytes;
        uint32_t cur_samples_per_ch = tx_block_bytes / tx_frame_bytes;
        uint32_t req_block_ms = (out_hz == 0U) ? 0U : (uint32_t)(((uint64_t)req_samples_per_ch * 1000ULL) / out_hz);
        uint32_t cur_block_ms = (out_hz == 0U) ? 0U : (uint32_t)(((uint64_t)cur_samples_per_ch * 1000ULL) / out_hz);
        printf(
            "[AUDIO][WARN] builtin playback shrinks tx_block %u->%u (%u ms->%u ms, out_ch=%u) to reduce underrun/jitter\r\n",
            requested_tx_block_bytes, tx_block_bytes, req_block_ms, cur_block_ms, out_channels);
    }
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC && src_channels != out_channels) {
        printf(
            "[AUDIO][INFO] builtin playback downmixes %u ch source to %u ch output; spatial effect may differ from i2s codec\r\n",
            src_channels, out_channels);
    }
    if (tx_block_bytes != logical_tx_block_bytes) {
        printf("[AUDIO][INFO] i2s dsp tx expands logical_tx=%u to dma_tx=%u, slots=%u, slot_word=%u\r\n",
               logical_tx_block_bytes, tx_block_bytes, tx_slot_count, tx_slot_word_bytes);
    }

    printf(
        "audio_io_start: play=%s cap=%s src_hz=%u play_hz=%u cap_hz=%u tx_block=%u rx_block=%u src_ch=%u out_ch=%u cap_ch=%u rec=%u\r\n",
        wave_player_backend_name(bsp_audio_engine.playback_backend),
        wave_player_backend_name(bsp_audio_engine.capture_backend), source_hz, out_hz, cap_hz, tx_block_bytes,
        rx_block_bytes, src_channels, out_channels, cap_channels, rec_path_enable ? 1U : 0U);

    audio_io_stop();
#if WAVE_PLAYER_ENABLE_REC
    /* Descriptors refer to this DMA ring/sequence generation only. */
    if (bsp_audio_engine.cap_queue != NULL) {
        xQueueReset(bsp_audio_engine.cap_queue);
    }
#endif
    wave_player_diag_reset();

    struct bflb_device_s *i2s0 = bsp_audio_engine.i2s_dev;
    if ((i2s_tx_enable || i2s_rx_enable) && i2s0 == NULL) {
        printf("wave_player: i2s backend requested but i2s device is missing\r\n");
        return -EINVAL;
    }

    if (i2s_tx_enable || i2s_rx_enable) {
        board_audio_pll_config_for_rate(i2s_tx_enable ? out_hz : cap_hz);

        struct bflb_i2s_config_s i2s_cfg;
        audio_fill_i2s_cfg(&i2s_cfg, i2s_tx_enable ? out_hz : cap_hz, i2s_channels);

#if defined(BFLB_PERIPHERAL_I2S0)
        bflb_peripheral_reset(BFLB_PERIPHERAL_I2S0);
#endif
        bflb_i2s_init(i2s0, &i2s_cfg);
        bflb_i2s_feature_control(i2s0, I2S_CMD_CHANNEL_LR_MERGE, !WAVE_PLAYER_I2S_DSP_MODE);
        bflb_i2s_link_txdma(i2s0, i2s_tx_enable);
        bflb_i2s_link_rxdma(i2s0, i2s_rx_enable);
    }

    struct bflb_dma_channel_config_s tx_config;
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC) {
        audio_fill_dma_tx_cfg(&tx_config);
    } else {
        audio_fill_dma_bl_tx_cfg(&tx_config);
    }

    if (bsp_audio_engine.dma_ch_tx == NULL) {
        printf("dma tx not configured\r\n");
        return -EINVAL;
    }
    bflb_dma_channel_init(bsp_audio_engine.dma_ch_tx, &tx_config);
    bflb_dma_channel_irq_attach(bsp_audio_engine.dma_ch_tx, dma_ch_tx_isr, NULL);

#if WAVE_PLAYER_ENABLE_REC
    if (rec_path_enable && bsp_audio_engine.dma_ch_rx != NULL && rx_block_bytes > 0U) {
        struct bflb_dma_channel_config_s rx_config;
        if (bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_I2S_CODEC) {
            audio_fill_dma_rx_cfg(&rx_config);
        } else {
            audio_fill_dma_bl_rx_cfg(&rx_config);
        }
        bflb_dma_channel_init(bsp_audio_engine.dma_ch_rx, &rx_config);
        bflb_dma_channel_irq_attach(bsp_audio_engine.dma_ch_rx, dma_ch_rx_isr, NULL);
    }
#endif

    int tx_result = wave_player_config_tx_chain(tx_block_bytes);
    if (tx_result != 0) {
        printf("tx dma lli reload failed: %d\r\n", tx_result);
        return -EINVAL;
    }

#if WAVE_PLAYER_ENABLE_REC
    if (rec_path_enable && bsp_audio_engine.dma_ch_rx != NULL && rx_block_bytes > 0U) {
        struct bflb_dma_channel_lli_transfer_s rx_pp[WAVE_PLAYER_CAP_DMA_BLOCKS];
        for (uint32_t i = 0U; i < (uint32_t)WAVE_PLAYER_CAP_DMA_BLOCKS; i++) {
            rx_pp[i].src_addr = bsp_audio_engine.dma_rx_info.fifo_addr;
            rx_pp[i].dst_addr = (uint32_t)(uintptr_t)bsp_audio_engine.cap_blocks[i];
            rx_pp[i].nbytes = rx_block_bytes;
        }

        int used_rx = bflb_dma_channel_lli_reload(
            bsp_audio_engine.dma_ch_rx, bsp_audio_engine.rx_llipool,
            (uint32_t)(sizeof(bsp_audio_engine.rx_llipool) / sizeof(bsp_audio_engine.rx_llipool[0])), rx_pp,
            (uint32_t)WAVE_PLAYER_CAP_DMA_BLOCKS);
        if (used_rx <= 0) {
            printf("rx dma lli reload failed: %d\r\n", used_rx);
            return -EINVAL;
        }
        bflb_dma_channel_lli_link_head(bsp_audio_engine.dma_ch_rx, bsp_audio_engine.rx_llipool, (uint32_t)used_rx);
    }
#endif

#if WAVE_PLAYER_ENABLE_REC
    if (rec_path_enable && bsp_audio_engine.dma_ch_rx != NULL && rx_block_bytes > 0U) {
        for (uint32_t i = 0U; i < (uint32_t)WAVE_PLAYER_CAP_DMA_BLOCKS; i++) {
            bflb_l1c_dcache_clean_invalidate_range((void *)bsp_audio_engine.cap_blocks[i], rx_block_bytes);
        }
    }
#endif

    bsp_audio_engine.src_hz = source_hz;
    bsp_audio_engine.out_hz = out_hz;
    bsp_audio_engine.cap_hz = cap_hz;
    bsp_audio_engine.src_channels = src_channels;
    bsp_audio_engine.out_channels = out_channels;
    bsp_audio_engine.cap_channels = cap_channels;
    bsp_audio_engine.tx_block_bytes = tx_block_bytes;
    bsp_audio_engine.logical_tx_block_bytes = logical_tx_block_bytes;
    bsp_audio_engine.rx_block_bytes = rx_block_bytes;
    bsp_audio_engine.tx_slot_count = tx_slot_count;
    bsp_audio_engine.tx_slot_word_bytes = tx_slot_word_bytes;
    audio_controls_set_tx_layout(tx_slot_count, tx_slot_word_bytes);
    bsp_audio_engine.tx_period_samples = tx_samples_per_ch;
    bsp_audio_engine.tx_total_samples = 0;

#if WAVE_PLAYER_ENABLE_REC
    bsp_audio_engine.rec_path_enabled = rec_path_enable && (rx_block_bytes > 0U);
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.dma_ch_rx != NULL) {
        bsp_audio_engine.cap_block_bytes = rx_block_bytes;
        bsp_audio_engine.cap_samples_per_ch =
            rx_block_bytes / ((uint32_t)bsp_audio_engine.cap_channels * (uint32_t)sizeof(int16_t));
        bsp_audio_engine.cap_isr_block_idx = 0U;
        bsp_audio_engine.cap_isr_seq = 0U;
        bsp_audio_engine.cap_total_samples = 0;
    } else {
        bsp_audio_engine.cap_block_bytes = 0;
        bsp_audio_engine.cap_samples_per_ch = 0;
        bsp_audio_engine.cap_isr_block_idx = 0U;
        bsp_audio_engine.cap_isr_seq = 0U;
        bsp_audio_engine.cap_total_samples = 0;
    }
#endif

    /* Rate setters retain each channel's native controls. A global volume
     * replay here would overwrite independently configured channel levels. */
    if (bsp_audio_engine.play_codec.drv != NULL) {
        int ret = audio_codec_set_sample_rate(&bsp_audio_engine.play_codec, out_hz);
        if (ret != 0 && ret != -2) {
            printf("wave_player: playback codec set_sample_rate(%u) failed: %d\r\n", out_hz, ret);
            return -EINVAL;
        }
    }
#if WAVE_PLAYER_ENABLE_REC
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.cap_codec.drv != NULL) {
        int ret = audio_codec_set_sample_rate(&bsp_audio_engine.cap_codec, cap_hz);
        if (ret != 0 && ret != -2) {
            printf("wave_player: capture codec set_sample_rate(%u) failed: %d\r\n", cap_hz, ret);
            return -EINVAL;
        }
    }
#if !defined(CONFIG_BSP_AUDIO_PCM)
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.dma_ch_rx != NULL) {
        wave_player_rec_prepare(cap_hz, cap_channels);
    }
#endif
#endif

    bflb_dma_channel_tcint_clear(bsp_audio_engine.dma_ch_tx);
#if WAVE_PLAYER_ENABLE_REC
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.dma_ch_rx != NULL) {
        bflb_dma_channel_tcint_clear(bsp_audio_engine.dma_ch_rx);
    }
#endif
    sem_drain(bsp_audio_engine.sem_tx_dma_done);
    bsp_audio_engine.tx_dma_completions = 0;
#if defined(CONFIG_BSP_AUDIO_PCM)
    if (i2s_tx_enable && !rec_path_enable) {
        bsp_audio_engine.io_started = true;
        return 0;
    }
#endif
    bflb_dma_channel_start(bsp_audio_engine.dma_ch_tx);
#if WAVE_PLAYER_ENABLE_REC
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.dma_ch_rx != NULL) {
        sem_drain(bsp_audio_engine.sem_rx_dma_done);
    }
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.dma_ch_rx != NULL) {
        bflb_dma_channel_start(bsp_audio_engine.dma_ch_rx);
    }
#endif

    if (i2s_tx_enable || i2s_rx_enable) {
        audio_i2s_update_data_enable(i2s_tx_enable, i2s_rx_enable);
        /* JY6311 clocks its DAC from BCLK. A volume write can read back
         * correctly while BCLK is stopped without updating the DAC gain.
         * Reapply the cached hardware controls while TX still sends zeros. */
        if (i2s_tx_enable && bsp_audio_engine.play_codec.drv != NULL &&
            audio_codec_sync_playback_controls(&bsp_audio_engine.play_codec) != 0) {
            printf("wave_player: playback codec control sync failed\r\n");
            audio_io_stop();
            return -EIO;
        }
    }
#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (bsp_audio_engine.playback_backend == WAVE_PLAYER_BACKEND_BL_CODEC && bsp_audio_engine.audac_dev != NULL) {
        (void)bflb_audac_link_rxdma(bsp_audio_engine.audac_dev, true);
        (void)bflb_audac_feature_control(bsp_audio_engine.audac_dev, AUDAC_CMD_PLAY_START, 0);
        WAVE_PLAYER_DIAG_SET_HW_FAULT_LAST(((uint32_t)bflb_audac_get_intstatus(bsp_audio_engine.audac_dev)) &
                                           (AUDAC_INTSTS_FIFO_UNDER | AUDAC_INTSTS_FIFO_OVER));
    }
#endif
#if WAVE_PLAYER_ENABLE_REC
#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    if (bsp_audio_engine.rec_path_enabled && bsp_audio_engine.capture_backend == WAVE_PLAYER_BACKEND_BL_CODEC &&
        bsp_audio_engine.auadc_dev != NULL) {
        (void)bflb_auadc_link_rxdma(bsp_audio_engine.auadc_dev, true);
        (void)bflb_auadc_feature_control(bsp_audio_engine.auadc_dev, AUADC_CMD_RECORD_START, 0);
    }
#endif
#endif
    bsp_audio_engine.io_started = true;
    return 0;
}

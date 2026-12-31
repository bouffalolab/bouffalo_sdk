/* SPDX-License-Identifier: Apache-2.0 */
#include "audio_pcm_transport.h"
#include "bflb_l1c.h"
#include "bflb_mtimer.h"
#include "board.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bflb_audac.h"
#include "bflb_auadc.h"
#if WAVE_PLAYER_ENABLE_RESAMPLE
#include "speex/speex_resampler.h"
#endif

#if WAVE_PLAYER_DIAG
void wave_player_diag_reset(void)
{
    memset((void *)&g_wave_diag, 0, sizeof(g_wave_diag));
}

static bool wave_player_diag_should_log(uint32_t cnt)
{
    if (cnt <= 4U) {
        return true;
    }

    return (cnt & (cnt - 1U)) == 0U;
}

static void wave_player_diag_note_source_underrun(bool resample_path, uint32_t need_bytes, uint32_t got_bytes,
                                                  uint32_t src_hz, uint8_t src_channels, uint32_t out_hz,
                                                  uint8_t out_channels)
{
    uint32_t short_bytes;
    uint32_t cnt;

    if (!g_wave_diag.tx_source_data_seen) {
        return;
    }

    if (need_bytes <= got_bytes) {
        return;
    }

    short_bytes = need_bytes - got_bytes;
    if (resample_path) {
        g_wave_diag.tx_resample_pad_cnt++;
        g_wave_diag.tx_resample_pad_bytes += short_bytes;
        cnt = g_wave_diag.tx_resample_pad_cnt;
        if (wave_player_diag_should_log(cnt)) {
            printf(
                "[AUDIO][XRUN] resample playback source underrun #%lu: short=%lu/%lu bytes, src=%luHz/%uch, out=%luHz/%uch\r\n",
                (unsigned long)cnt, (unsigned long)short_bytes, (unsigned long)need_bytes, (unsigned long)src_hz,
                (unsigned)src_channels, (unsigned long)out_hz, (unsigned)out_channels);
        }
        return;
    }

    g_wave_diag.tx_rb_under_cnt++;
    g_wave_diag.tx_rb_under_bytes += short_bytes;
    cnt = g_wave_diag.tx_rb_under_cnt;
    if (wave_player_diag_should_log(cnt)) {
        printf(
            "[AUDIO][XRUN] direct playback source underrun #%lu: short=%lu/%lu bytes, src=%luHz/%uch, out=%luHz/%uch\r\n",
            (unsigned long)cnt, (unsigned long)short_bytes, (unsigned long)need_bytes, (unsigned long)src_hz,
            (unsigned)src_channels, (unsigned long)out_hz, (unsigned)out_channels);
    }
}

static void wave_player_diag_poll_playback_hw_xrun(void)
{
#ifdef CONFIG_BSP_AUDIO_CODEC_BL_ENABLE
    const uint32_t fault_mask = AUDAC_INTSTS_FIFO_UNDER | AUDAC_INTSTS_FIFO_OVER;
    uint32_t status;
    uint32_t new_fault;
    uint32_t cnt;

    if (g_audio.playback_backend != WAVE_PLAYER_BACKEND_BL_CODEC || g_audio.audac_dev == NULL || !g_audio.io_started) {
        g_wave_diag.tx_hw_fault_last = 0U;
        return;
    }

    status = ((uint32_t)bflb_audac_get_intstatus(g_audio.audac_dev)) & fault_mask;
    new_fault = status & ~g_wave_diag.tx_hw_fault_last;

    if ((new_fault & AUDAC_INTSTS_FIFO_UNDER) != 0U) {
        g_wave_diag.tx_hw_fifo_under_cnt++;
        cnt = g_wave_diag.tx_hw_fifo_under_cnt;
        if (wave_player_diag_should_log(cnt)) {
            printf("[AUDIO][XRUN] builtin audac fifo underrun #%lu: play_hz=%lu, out_ch=%u, tx_block=%lu\r\n",
                   (unsigned long)cnt, (unsigned long)g_audio.out_hz, (unsigned)g_audio.out_channels,
                   (unsigned long)g_audio.tx_block_bytes);
        }
    }

    if ((new_fault & AUDAC_INTSTS_FIFO_OVER) != 0U) {
        g_wave_diag.tx_hw_fifo_over_cnt++;
        cnt = g_wave_diag.tx_hw_fifo_over_cnt;
        if (wave_player_diag_should_log(cnt)) {
            printf("[AUDIO][XRUN] builtin audac fifo overrun #%lu: play_hz=%lu, out_ch=%u, tx_block=%lu\r\n",
                   (unsigned long)cnt, (unsigned long)g_audio.out_hz, (unsigned)g_audio.out_channels,
                   (unsigned long)g_audio.tx_block_bytes);
        }
    }

    g_wave_diag.tx_hw_fault_last = status;
#endif
}
#define WAVE_PLAYER_DIAG_TX_SEM_TAKE() \
    do {                               \
        g_wave_diag.tx_sem_take_cnt++; \
    } while (0)
#define WAVE_PLAYER_DIAG_TX_FILL() \
    do {                           \
        g_wave_diag.tx_fill_cnt++; \
    } while (0)
#else

static inline void wave_player_diag_note_source_underrun(bool resample_path, uint32_t need_bytes, uint32_t got_bytes,
                                                         uint32_t src_hz, uint8_t src_channels, uint32_t out_hz,
                                                         uint8_t out_channels)
{
    (void)resample_path;
    (void)need_bytes;
    (void)got_bytes;
    (void)src_hz;
    (void)src_channels;
    (void)out_hz;
    (void)out_channels;
}

static inline void wave_player_diag_poll_playback_hw_xrun(void)
{
}

#define WAVE_PLAYER_DIAG_TX_SEM_TAKE() \
    do {                               \
    } while (0)
#define WAVE_PLAYER_DIAG_TX_FILL() \
    do {                           \
    } while (0)
#endif

static uint32_t rb_read_block_aligned(Ring_Buffer_Type *rb, uint8_t *dst, uint32_t dst_bytes, uint32_t frame_bytes)
{
    uint32_t avail = Ring_Buffer_Get_Length(rb);
    uint32_t read_bytes = (avail < dst_bytes) ? avail : dst_bytes;

    read_bytes = (read_bytes / frame_bytes) * frame_bytes;
    if (read_bytes > 0U) {
        Ring_Buffer_Read(rb, dst, read_bytes);
    }
    if (read_bytes < dst_bytes) {
        memset(dst + read_bytes, 0, dst_bytes - read_bytes);
    }

    return read_bytes;
}

void pcm_fill_pcm_block(int16_t *dst, const int16_t *src, uint32_t src_bytes, uint32_t src_channels,
                        uint32_t dst_channels, uint32_t dst_block_bytes)
{
    uint16_t muted = audio_controls_get_speaker_mute_mask();
    if (audio_controls_playback_is_muted()) {
        memset(dst, 0, dst_block_bytes);
        bflb_l1c_dcache_clean_range((void *)dst, dst_block_bytes);
        return;
    }
    if (src_channels == 0U) {
        src_channels = 1U;
    }
    if (src_channels > 2U) {
        src_channels = 2U;
    }
    if (dst_channels == 0U) {
        dst_channels = 1U;
    }
    if (dst_channels > 2U) {
        dst_channels = 2U;
    }

#if WAVE_PLAYER_I2S_DSP_MODE
    if (g_audio.playback_backend == WAVE_PLAYER_BACKEND_I2S_CODEC && g_audio.tx_slot_count >= dst_channels &&
        g_audio.tx_slot_word_bytes == (uint8_t)sizeof(int16_t)) {
        uint8_t slot_count = g_audio.tx_slot_count;
        uint32_t frame_words = (uint32_t)slot_count;
        uint32_t n = src_bytes / (src_channels * (uint32_t)sizeof(int16_t));
        uint32_t max_n = dst_block_bytes / (frame_words * (uint32_t)g_audio.tx_slot_word_bytes);

        if (n > max_n) {
            n = max_n;
        }
        if (src == NULL) {
            n = 0U;
        }
        if (n > 0U) {
            for (uint32_t i = 0; i < n; i++) {
                int16_t l;
                int16_t r;

                if (src_channels == 2U) {
                    l = src[i * 2U + 0U];
                    r = src[i * 2U + 1U];
                } else {
                    l = src[i];
                    r = l;
                }

                for (uint8_t slot = 0U; slot < slot_count; slot++) {
                    int16_t value = ((slot & 0x01U) != 0U && dst_channels >= 2U) ? r : l;
                    dst[i * frame_words + slot] = (muted & (1U << slot)) ? 0 : value;
                }
            }
        }
        uint32_t used_bytes = n * frame_words * (uint32_t)sizeof(int16_t);
        if (used_bytes < dst_block_bytes) {
            memset(((uint8_t *)dst) + used_bytes, 0, dst_block_bytes - used_bytes);
        }
        bflb_l1c_dcache_clean_range((void *)dst, dst_block_bytes);
        return;
    }
#endif

    uint32_t n = src_bytes / (src_channels * sizeof(int16_t));
    const uint32_t max_n = dst_block_bytes / (dst_channels * sizeof(int16_t));
    if (n > max_n) {
        n = max_n;
    }

    if (src == NULL || n == 0) {
        memset(dst, 0, dst_block_bytes);
        bflb_l1c_dcache_clean_range((void *)dst, dst_block_bytes);
        return;
    }

    if (dst_channels == 2) {
        if (src_channels == 2) {
            memcpy(dst, src, n * 2U * sizeof(int16_t));
        } else {
            for (int i = (int)n - 1; i >= 0; i--) {
                int16_t v = src[i];
                dst[i * 2 + 0] = v;
                dst[i * 2 + 1] = v;
            }
        }
    } else {
        if (src_channels == 2) {
            for (uint32_t i = 0; i < n; i++) {
                int32_t l = src[i * 2 + 0];
                int32_t r = src[i * 2 + 1];
                dst[i] = (int16_t)((l + r) / 2);
            }
        } else {
            memcpy(dst, src, n * sizeof(int16_t));
        }
    }

    uint32_t used_bytes = n * (uint32_t)dst_channels * (uint32_t)sizeof(int16_t);
    if (used_bytes < dst_block_bytes) {
        memset(((uint8_t *)dst) + used_bytes, 0, dst_block_bytes - used_bytes);
    }

    for (uint32_t i = 0; muted != 0U && i < n; ++i) {
        for (uint8_t channel = 0; channel < dst_channels; ++channel) {
            if (muted & (1U << channel)) {
                dst[i * dst_channels + channel] = 0;
            }
        }
    }
    bflb_l1c_dcache_clean_range((void *)dst, dst_block_bytes);
}

void audio_pcm_playback_task(void *arg)
{
    wave_player_cfg_t *cfg = (wave_player_cfg_t *)arg;
    bool stop_audio = false;
    uint32_t tx_block_bytes = 0U;
    int16_t *src_pcm = NULL;
#if WAVE_PLAYER_ENABLE_RESAMPLE
    int16_t *resampled_pcm = NULL;
    uint32_t src_have_per_ch = 0;
    SpeexResamplerState *resampler = NULL;
#endif

    if (cfg == NULL || cfg->wave_rb == NULL || cfg->pcm_ping == NULL || cfg->pcm_pong == NULL ||
        cfg->pcm_fill == NULL || cfg->audio_stop == NULL || cfg->sem_tx_dma_done == NULL) {
        printf("wave_player: bad cfg\r\n");
        stop_audio = (cfg != NULL && cfg->audio_stop != NULL && g_audio.io_started);
        goto cleanup;
    }

    uint8_t src_channels = cfg->src_channels;
    if (src_channels == 0) {
        src_channels = 1;
    }
    if (src_channels > 2) {
        src_channels = 2;
    }

    uint8_t out_channels = cfg->out_channels;
    if (out_channels == 0) {
        out_channels = 1;
    }
    if (out_channels > 2) {
        out_channels = 2;
    }

    uint32_t src_hz = cfg->src_sample_rate_hz;
    if (src_hz == 0U) {
        src_hz = 16000U;
    }
    uint32_t out_hz = cfg->output_sample_rate_hz;
    if (out_hz == 0U) {
        out_hz = src_hz;
    }
#if !WAVE_PLAYER_ENABLE_RESAMPLE
    out_hz = src_hz;
#endif

    const uint32_t sample_bytes = (uint32_t)sizeof(int16_t);
    const uint32_t out_frame_bytes = (uint32_t)out_channels * sample_bytes;
    const uint32_t src_frame_bytes = (uint32_t)src_channels * sample_bytes;
    uint32_t out_samples_per_ch = 0;
    uint32_t src_block_bytes = 0;
    uint32_t src_alloc_bytes = 0U;
    uint32_t logical_tx_block_bytes = 0U;

    tx_block_bytes = cfg->tx_block_bytes;
    logical_tx_block_bytes = cfg->logical_tx_block_bytes;
    if (logical_tx_block_bytes == 0U) {
        logical_tx_block_bytes = tx_block_bytes;
    }

    if (tx_block_bytes == 0U || tx_block_bytes > WAVE_PLAYER_TX_PCM_BYTES_MAX || logical_tx_block_bytes == 0U ||
        (logical_tx_block_bytes % out_frame_bytes) != 0U) {
        printf("wave_player: bad tx_block=%u logical=%u, frame=%u, max=%u\r\n", tx_block_bytes, logical_tx_block_bytes,
               out_frame_bytes, (unsigned)WAVE_PLAYER_TX_PCM_BYTES_MAX);
        stop_audio = true;
        goto cleanup;
    }

    out_samples_per_ch = logical_tx_block_bytes / out_frame_bytes;
    if (out_samples_per_ch == 0U) {
        printf("wave_player: out_samples_per_ch is zero\r\n");
        stop_audio = true;
        goto cleanup;
    }

    {
        uint64_t src_block_bytes_u64 = (uint64_t)out_samples_per_ch * (uint64_t)src_channels * (uint64_t)sample_bytes;
        if (src_block_bytes_u64 > (uint64_t)UINT32_MAX) {
            printf("wave_player: src_block_bytes overflow (%llu)\r\n", (unsigned long long)src_block_bytes_u64);
            stop_audio = true;
            goto cleanup;
        }
        src_block_bytes = (uint32_t)src_block_bytes_u64;
    }

#if WAVE_PLAYER_ENABLE_RESAMPLE
    bool use_resample = (src_hz != out_hz);
    uint32_t src_need_per_ch = 0;
    src_alloc_bytes = src_block_bytes;

    if (use_resample) {
        uint64_t src_need_per_ch_u64 =
            (((uint64_t)out_samples_per_ch * (uint64_t)src_hz + (uint64_t)out_hz - 1U) / (uint64_t)out_hz) + 16U;
        uint64_t src_cap_per_ch_u64 = src_need_per_ch_u64 + 16U;
        uint64_t src_alloc_bytes_u64 = src_cap_per_ch_u64 * (uint64_t)src_channels * (uint64_t)sample_bytes;

        if (src_need_per_ch_u64 > (uint64_t)UINT32_MAX || src_alloc_bytes_u64 > (uint64_t)UINT32_MAX) {
            printf("wave_player: resample block overflow need=%llu alloc=%llu\r\n",
                   (unsigned long long)src_need_per_ch_u64, (unsigned long long)src_alloc_bytes_u64);
            stop_audio = true;
            goto cleanup;
        }
        src_need_per_ch = (uint32_t)src_need_per_ch_u64;
        src_alloc_bytes = (uint32_t)src_alloc_bytes_u64;
    }
#else
    src_alloc_bytes = src_block_bytes;
#endif

    src_pcm = (int16_t *)pvPortMalloc(src_alloc_bytes);
    if (src_pcm == NULL) {
        printf("wave_player: alloc scratch failed\r\n");
        stop_audio = true;
        goto cleanup;
    }
#if WAVE_PLAYER_ENABLE_RESAMPLE
    if (use_resample) {
        int err = RESAMPLER_ERR_SUCCESS;
        resampled_pcm = (int16_t *)pvPortMalloc(src_block_bytes);
        if (resampled_pcm == NULL) {
            printf("wave_player: alloc resample buf failed\r\n");
            stop_audio = true;
            goto cleanup;
        } else {
            resampler = speex_resampler_init((spx_uint32_t)src_channels, (spx_uint32_t)src_hz, (spx_uint32_t)out_hz,
                                             WAVE_PLAYER_RESAMPLE_QUALITY, &err);
            if (resampler == NULL || err != RESAMPLER_ERR_SUCCESS) {
                printf("wave_player: resampler init failed, err=%d\r\n", err);
                stop_audio = true;
                goto cleanup;
            } else {
                (void)speex_resampler_skip_zeros(resampler);
                printf("wave_player: enable resample %u->%u, ch=%u, q=%d\r\n", src_hz, out_hz, src_channels,
                       WAVE_PLAYER_RESAMPLE_QUALITY);
            }
        }
    }
#endif

    if (!audio_pcm_player_wait_reference()) {
        stop_audio = true;
        goto cleanup;
    }

    bool need_prime_pong = false;
    bool dma_started = false;
    uint32_t last_refill_completion = g_audio.tx_dma_completions;
    uint32_t prime_source_bytes = src_block_bytes;
#if WAVE_PLAYER_ENABLE_RESAMPLE
    if (use_resample) {
        prime_source_bytes = src_need_per_ch * src_frame_bytes;
    }
#endif
    /* The producer may fill the ring while ping and pong are prepared. Cap
     * the extra source reserve to the actual ring capacity. */
    uint32_t ring_capacity = Ring_Buffer_Get_Size(cfg->wave_rb);
    if (prime_source_bytes > ring_capacity) {
        prime_source_bytes = ring_capacity - ring_capacity % src_frame_bytes;
    }
#if WAVE_PLAYER_ENABLE_RESAMPLE
    uint32_t resample_epoch = playback_flush_epoch;
#endif

    while (1) {
        if (g_audio.stop) {
            break;
        }
        uint32_t block_epoch = playback_flush_epoch;
#if WAVE_PLAYER_ENABLE_RESAMPLE
        if (resample_epoch != block_epoch) {
            src_have_per_ch = 0;
            if (resampler != NULL)
                speex_resampler_reset_mem(resampler);
            resample_epoch = block_epoch;
        }
#endif
        wave_player_diag_poll_playback_hw_xrun();
        int16_t *play_pcm = src_pcm;
        uint32_t src_read_bytes = src_block_bytes;
#if WAVE_PLAYER_ENABLE_RESAMPLE
        uint32_t retry = 0;
        if (use_resample) {
            while (src_have_per_ch < src_need_per_ch) {
                uint32_t read_need_samples = src_need_per_ch - src_have_per_ch;
                uint32_t read_need_bytes = read_need_samples * (uint32_t)src_channels * sample_bytes;
                uint32_t rb_avail = Ring_Buffer_Get_Length(cfg->wave_rb);
                uint32_t read_bytes = (rb_avail < read_need_bytes) ? rb_avail : read_need_bytes;
                uint32_t write_off_bytes = src_have_per_ch * (uint32_t)src_channels * sample_bytes;

                read_bytes = (read_bytes / src_frame_bytes) * src_frame_bytes;

                if (read_bytes > 0) {
                    Ring_Buffer_Read(cfg->wave_rb, ((uint8_t *)src_pcm) + write_off_bytes, read_bytes);
                    src_have_per_ch += read_bytes / ((uint32_t)src_channels * sample_bytes);
                }

                if (read_bytes < read_need_bytes) {
                    /* The next DMA completion releases the buffer we need
                     * to refill. Give the producer until that event before
                     * declaring an underrun. */
                    bool steady = dma_started && !need_prime_pong;
                    if (g_audio.stop || block_epoch != playback_flush_epoch) {
                        break;
                    }
                    if (g_audio.playback_eos || (steady && (!g_audio.startup_buffered ||
                                                            g_audio.tx_dma_completions != last_refill_completion))) {
                        uint32_t pad_bytes = read_need_bytes - read_bytes;
                        memset(((uint8_t *)src_pcm) + write_off_bytes + read_bytes, 0, pad_bytes);
                        if (!g_audio.playback_eos) {
                            wave_player_diag_note_source_underrun(true, read_need_bytes, read_bytes, src_hz,
                                                                  src_channels, out_hz, out_channels);
                        }
                        src_have_per_ch += pad_bytes / ((uint32_t)src_channels * sample_bytes);
                        break;
                    } else {
                        if (!steady && !g_audio.startup_buffered && retry++ > 100) {
                            break;
                        }
                        if (read_bytes) {
                            xSemaphoreGive(cfg->sem_wave_rb_space);
                        }
                        vTaskDelay(1);
                    }
                }
            }

            if (g_audio.stop) {
                break;
            }
            spx_uint32_t in_len = src_have_per_ch;
            spx_uint32_t out_len = out_samples_per_ch;
            int err = speex_resampler_process_interleaved_int(resampler, src_pcm, &in_len, resampled_pcm, &out_len);
            if (err != RESAMPLER_ERR_SUCCESS) {
                printf("wave_player: resample failed (%d), mute block\r\n", err);
                out_len = 0;
                in_len = 0;
            }

            if (in_len < src_have_per_ch) {
                uint32_t remain_per_ch = src_have_per_ch - in_len;
                memmove(src_pcm, src_pcm + (in_len * (spx_uint32_t)src_channels),
                        remain_per_ch * (uint32_t)src_channels * sizeof(int16_t));
                src_have_per_ch = remain_per_ch;
            } else {
                src_have_per_ch = 0;
            }

            if (out_len < out_samples_per_ch) {
                memset(resampled_pcm + out_len * (spx_uint32_t)src_channels, 0,
                       (out_samples_per_ch - out_len) * (uint32_t)src_channels * sizeof(int16_t));
            }

            play_pcm = resampled_pcm;
        } else
#endif
        {
            bool steady = dma_started && !need_prime_pong;
            while (Ring_Buffer_Get_Length(cfg->wave_rb) < src_block_bytes && !g_audio.playback_eos && !g_audio.stop &&
                   block_epoch == playback_flush_epoch && g_audio.startup_buffered &&
                   (!steady || g_audio.tx_dma_completions == last_refill_completion)) {
                vTaskDelay(1);
            }
            if (g_audio.stop) {
                break;
            }
            src_read_bytes = rb_read_block_aligned(cfg->wave_rb, (uint8_t *)src_pcm, src_block_bytes, src_frame_bytes);
            if (dma_started && !need_prime_pong && !g_audio.playback_eos && src_read_bytes < src_block_bytes) {
                wave_player_diag_note_source_underrun(false, src_block_bytes, src_read_bytes, src_hz, src_channels,
                                                      out_hz, out_channels);
            }
        }

        if (Ring_Buffer_Get_Length(cfg->wave_rb) < (Ring_Buffer_Get_Size(cfg->wave_rb) >> 1)) {
            xSemaphoreGive(cfg->sem_wave_rb_space);
        }
        if (!dma_started) {
            if (block_epoch != playback_flush_epoch) {
                memset(play_pcm, 0, src_block_bytes);
            }
            audio_pcm_prepare_playback(play_pcm, src_block_bytes);
            if (playback_frame_cb != NULL) {
                playback_frame_cb(play_pcm, out_samples_per_ch, out_hz, src_channels, playback_frame_user_data);
            }
            cfg->pcm_fill(cfg->pcm_ping, play_pcm, src_block_bytes, src_channels, (int)out_channels, tx_block_bytes);
            dma_started = true;
            need_prime_pong = true;
            continue;
        }

        if (need_prime_pong) {
            if (block_epoch != playback_flush_epoch) {
                memset(play_pcm, 0, src_block_bytes);
            }
            audio_pcm_prepare_playback(play_pcm, src_block_bytes);
            if (playback_frame_cb != NULL) {
                playback_frame_cb(play_pcm, out_samples_per_ch, out_hz, src_channels, playback_frame_user_data);
            }
            cfg->pcm_fill(cfg->pcm_pong, play_pcm, src_block_bytes, src_channels, (int)out_channels, tx_block_bytes);
            need_prime_pong = false;
            if (g_audio.startup_buffered) {
                /* Both DMA halves are prepared; only the following period
                 * must fit in the ring, even when resampling down. */
                while (!g_audio.stop && !g_audio.playback_eos &&
                       Ring_Buffer_Get_Length(cfg->wave_rb) < prime_source_bytes) {
                    vTaskDelay(1);
                }
            }
            if (g_audio.stop) {
                break;
            }
            g_audio.tx_ready = 2;
            g_audio.tx_queue_epoch = playback_flush_epoch;
            audio_pcm_player_started();
            if (g_audio.stop) {
                break;
            }
            last_refill_completion = g_audio.tx_dma_completions;
            g_audio.playback_primed = true;
            continue;
        }
        int16_t *out = wave_player_tx_queue_acquire();
        while (out == NULL && !g_audio.stop) {
            (void)xTaskNotifyWait(0U, WAVE_PLAYER_TX_DONE_NOTIFY_BIT, NULL, portMAX_DELAY);
            out = wave_player_tx_queue_acquire();
        }
        if (g_audio.stop) {
            break;
        }
        if (block_epoch != playback_flush_epoch) {
            memset(play_pcm, 0, src_block_bytes);
#if WAVE_PLAYER_ENABLE_RESAMPLE
            src_have_per_ch = 0;
            if (resampler != NULL)
                speex_resampler_reset_mem(resampler);
#endif
        }
        last_refill_completion = g_audio.tx_dma_completions;
        WAVE_PLAYER_DIAG_TX_SEM_TAKE();
        wave_player_diag_poll_playback_hw_xrun();

        audio_pcm_prepare_playback(play_pcm, src_block_bytes);
        if (playback_frame_cb != NULL) {
            playback_frame_cb(play_pcm, out_samples_per_ch, out_hz, src_channels, playback_frame_user_data);
        }
        cfg->pcm_fill(out, play_pcm, src_block_bytes, src_channels, (int)out_channels, tx_block_bytes);
        bool submitted = wave_player_tx_queue_submit(block_epoch);
        WAVE_PLAYER_DIAG_TX_FILL();
        /* Allow the ready PCM and one zero-loop reload to reach the FIFO. */
        if (submitted && g_audio.playback_eos && !g_audio.drain_fence_valid) {
            taskENTER_CRITICAL();
            if (g_audio.playback_eos && block_epoch == playback_flush_epoch &&
                Ring_Buffer_Get_Length(cfg->wave_rb) == 0U) {
                enum { FIFO_AND_SERIALIZER_FRAMES = 33 };
                g_audio.drain_start_completion = g_audio.tx_dma_completions;
                uint32_t tail_samples = FIFO_AND_SERIALIZER_FRAMES;
#if WAVE_PLAYER_ENABLE_RESAMPLE
                if (use_resample) {
                    tail_samples += speex_resampler_get_output_latency(resampler) +
                                    ((uint64_t)src_have_per_ch * out_hz + src_hz - 1U) / src_hz;
                }
#endif
                g_audio.drain_periods =
                    WAVE_PLAYER_TX_QUEUE_BLOCKS + 2U + (tail_samples + out_samples_per_ch - 1U) / out_samples_per_ch;
                g_audio.drain_fence_valid = true;
            }
            taskEXIT_CRITICAL();
        }
    }
    printf("wave_player: stopping\r\n");
    stop_audio = true;

cleanup:
    audio_pcm_player_failed();
    /* Unblock sources before recording finalization can wait for their file lock. */
    g_audio.stop = true;
    if (g_audio.sem_wave_rb_space != NULL) {
        xSemaphoreGive(g_audio.sem_wave_rb_space);
    }
    if (stop_audio && cfg != NULL && cfg->audio_stop != NULL) {
        cfg->audio_stop();
    }
    if (stop_audio && g_audio.io_started) {
        /* Capture still owns the transport. Send zeros without changing RX. */
        bflb_dma_channel_stop(g_audio.dma_ch_tx);
        wave_player_tx_reset(0);
        bflb_dma_channel_tcint_clear(g_audio.dma_ch_tx);
        bflb_dma_channel_start(g_audio.dma_ch_tx);
    }
#if WAVE_PLAYER_ENABLE_RESAMPLE
    if (resampler != NULL) {
        speex_resampler_destroy(resampler);
    }
    if (resampled_pcm != NULL) {
        vPortFree(resampled_pcm);
    }
#endif
    if (src_pcm != NULL) {
        vPortFree(src_pcm);
    }
    /* Publish task exit only after TX has stopped or is sending zeros. */
    taskENTER_CRITICAL();
    g_audio.stop = false;
    g_audio.playback_primed = false;
    g_audio.startup_buffered = false;
    g_audio.wave_task = NULL;
    taskEXIT_CRITICAL();
    xSemaphoreGive(g_audio.sem_wave_rb_space);
    vTaskDelete(NULL);
}

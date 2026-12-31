/* SPDX-License-Identifier: Apache-2.0 */
#include "audio_pcm_transport.h"
#include "bflb_l1c.h"
#include "bflb_mtimer.h"
#include "board.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#if WAVE_PLAYER_ENABLE_REC && WAVE_PLAYER_ENABLE_REC_RB
#ifdef CONFIG_PSRAM
ATTR_NOINIT_PSRAM_SECTION int16_t g_rec_pcm[WAVE_PLAYER_REC_MAX_SAMPLES];
#else
int16_t g_rec_pcm[WAVE_PLAYER_REC_MAX_SAMPLES];
#endif
#endif

#if WAVE_PLAYER_ENABLE_REC
void audio_cap_proc(void *arg)
{
    (void)arg;
    cap_msg_t msg;

    for (;;) {
        if (g_audio.cap_queue == NULL) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (xQueueReceive(g_audio.cap_queue, &msg, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (!g_audio.rec_enable || msg.epoch != g_audio.cap_epoch || msg.block_idx >= WAVE_PLAYER_CAP_DMA_BLOCKS ||
            msg.channels == 0U || msg.channels > WAVE_PLAYER_REC_CHANNELS || msg.samples_per_ch == 0U ||
            msg.samples_per_ch > WAVE_PLAYER_CAP_MAX_SAMPLES_PER_CH ||
            msg.nbytes != msg.samples_per_ch * msg.channels * sizeof(int16_t)) {
            continue;
        }
        {
            /* The next block is already being written by DMA. Drop queued
             * descriptors whose buffer is being reused, including at wrap. */
            uint32_t lag = g_audio.cap_isr_seq - msg.seq;
            WAVE_PLAYER_DIAG_NOTE_RX_LAG(lag);
            if (lag >= WAVE_PLAYER_CAP_DMA_BLOCKS - 1U) {
                continue;
            }
        }
        const int16_t *samples = g_audio.cap_blocks[msg.block_idx];
        bflb_l1c_dcache_invalidate_range((void *)samples, msg.nbytes);
        wave_player_rec_frame_t frame = {
            .samples = samples,
            .samples_per_channel = msg.samples_per_ch,
            .sample_rate_hz = msg.hz,
            .channels = msg.channels,
            .layout = g_audio.capture_layout,
            .muted_mic_mask = wave_player_get_mic_mute_mask(),
            .sequence = msg.seq,
            .epoch = msg.epoch,
            .first_sample_index = msg.first_sample_index,
        };
        bool timed_complete = false;
        taskENTER_CRITICAL();
        if (!g_audio.rec_enable || !g_audio.rec_path_enabled || msg.epoch != g_audio.cap_epoch ||
            (g_audio.rec_duration_ms != 0U && g_audio.rec_stop)) {
            taskEXIT_CRITICAL();
            continue;
        }
        if (g_audio.rec_duration_ms != 0U) {
            if (frame.first_sample_index != g_audio.rec_received_samples) {
                g_audio.rec_discontinuous = true;
                g_audio.rec_stop = true;
                taskEXIT_CRITICAL();
                continue;
            }
            uint64_t target = ((uint64_t)frame.sample_rate_hz * g_audio.rec_duration_ms + 999U) / 1000U;
            uint64_t remaining = target - g_audio.rec_received_samples;
            if (remaining <= frame.samples_per_channel) {
                frame.samples_per_channel = (uint32_t)remaining;
                timed_complete = true;
            }
            g_audio.rec_received_samples += frame.samples_per_channel;
        }
        taskEXIT_CRITICAL();
#if WAVE_PLAYER_ENABLE_REC_RB
        /* Snapshot every slot before an application callback can block on SD. */
        uint32_t capacity = frame.sample_rate_hz * WAVE_PLAYER_REC_SECONDS;
        if (capacity > WAVE_PLAYER_REC_MAX_FRAMES) {
            capacity = WAVE_PLAYER_REC_MAX_FRAMES;
        }
        taskENTER_CRITICAL();
        if (capacity > 0U && g_audio.rec_enable && msg.epoch == g_audio.cap_epoch) {
            if (g_audio.rec_sample_rate_hz != frame.sample_rate_hz || g_audio.rec_channels != frame.channels ||
                g_audio.rec_capacity != capacity) {
                g_audio.rec_write = 0U;
                g_audio.rec_filled = false;
            }
            g_audio.rec_capacity = capacity;
            g_audio.rec_sample_rate_hz = frame.sample_rate_hz;
            g_audio.rec_channels = frame.channels;
            uint32_t offset = 0U;
            while (offset < frame.samples_per_channel) {
                uint32_t count = frame.samples_per_channel - offset;
                uint32_t available = capacity - g_audio.rec_write;
                if (count > available) {
                    count = available;
                }
                int16_t *output = &g_rec_pcm[g_audio.rec_write * frame.channels];
                memcpy(output, &samples[offset * frame.channels], count * frame.channels * sizeof(int16_t));
                if (frame.muted_mic_mask != 0U) {
                    for (uint32_t i = 0; i < count; ++i) {
                        for (uint8_t c = 0; c < frame.channels; ++c) {
                            if (frame.muted_mic_mask & (1U << c)) {
                                output[i * frame.channels + c] = 0;
                            }
                        }
                    }
                }
                offset += count;
                g_audio.rec_write += count;
                if (g_audio.rec_write == capacity) {
                    g_audio.rec_write = 0U;
                    g_audio.rec_filled = true;
                }
            }
        }
        taskEXIT_CRITICAL();
#endif
        wave_player_rec_cb_t callback = NULL;
        void *callback_context = NULL;
        taskENTER_CRITICAL();
        /* Stop may have invalidated this descriptor after the first check. */
        if (g_audio.rec_enable && g_audio.rec_path_enabled && msg.epoch == g_audio.cap_epoch) {
            callback = g_audio.rec_cb;
            callback_context = g_audio.rec_cb_user_data;
            g_audio.rec_callback_active = (callback != NULL);
        }
        taskEXIT_CRITICAL();
        if (callback != NULL) {
            callback(&frame, callback_context);
            taskENTER_CRITICAL();
            g_audio.rec_callback_active = false;
            taskEXIT_CRITICAL();
        }
        if (timed_complete) {
            taskENTER_CRITICAL();
            if (msg.epoch == g_audio.cap_epoch) {
                g_audio.rec_stop = true;
            }
            taskEXIT_CRITICAL();
        }
    }
}
#endif

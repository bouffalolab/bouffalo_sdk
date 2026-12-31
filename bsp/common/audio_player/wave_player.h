/*
 * Audio Output Interface
 */

#ifndef WAVE_PLAYER_H
#define WAVE_PLAYER_H

#include "../audio_pcm/audio_pcm_hw.h"

/* Direct playback lifecycle APIs are available only without BSP_AUDIO_PCM.
 * PCM builds use audio_pcm as the sole frontend to the shared engine.
 * Initialize once from a single owner before calling other player APIs.
 * A successful init is retained across stop/start and recording sessions;
 * another init returns -1 without changing that instance. deinit is not
 * implemented. On failure, no RTOS objects/tasks are retained and init may be
 * retried; board/codec writes are reapplied, not undone. DMA channels are
 * requested by backend (I2S/AUDAC/AUADC) and retained for the engine lifetime;
 * failed initialization returns them. No DMA is started by
 * init. Do not call start/recording APIs unless init returned 0. */
#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_init(const wave_player_hw_cfg_t *hw_cfg);
void wave_player_deinit(void);
/* Configure before the first start. After stop, start restores the retained
 * format and current recording-enable setting. Configuration errors propagate
 * without starting a playback task; an unconfigured start returns -EINVAL. */
int wave_player_start(void);
/* File playback primes two periods and reserves one period before starting TX.
 * The producer must call wave_player_drain() at natural EOF. */
int wave_player_start_buffered(void);
#endif
/* Start one background PCM source after configuring/starting playback. The
 * callback owns arg on success and must release its resources before returning.
 * Exit on a short feed or !is_running; stop waits for the callback to return.
 * The callback may call stop itself. Serialize start with other player controls. */
#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_start_source_task(void (*run)(void *), void *arg);
#endif
/* Snapshot for source cancellation; paused playback remains running. */
bool wave_player_is_running(void);
#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_suspend(void);
int wave_player_resume(void);
int wave_player_stop(void);
int wave_player_write(const int16_t *data, uint32_t samples);
#endif
#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_feed(uint8_t *data, uint32_t len);
#endif
/* Queued source PCM, excluding PCM prefetched by the player/resampler and
 * blocks scheduled for DMA. This is a snapshot, not a latency measurement
 * or a reservation. */
uint32_t wave_player_get_buffered_bytes(void);
/* Discard oldest complete source PCM frames beyond this byte budget. Returns
 * bytes discarded; preserves newer PCM, prefetched PCM and scheduled DMA
 * blocks. This limits queued backlog; trim(0) does not immediately silence
 * output. Use flush to invalidate pending source playback, and mute/stop
 * to control output. */
#if !defined(CONFIG_BSP_AUDIO_PCM)
uint32_t wave_player_trim_buffer(uint32_t max_bytes);
uint32_t wave_player_feed_blocking(uint8_t *data, uint32_t len);
#endif
/* Wait for queued/prefetched PCM and DMA output. Pausing keeps the wait active;
 * stopping cancels it. Call from the source task, not the playback task. */
#if !defined(CONFIG_BSP_AUDIO_PCM)
void wave_player_drain(void);
void wave_player_config(uint32_t samplerate_hz, uint32_t tx_block_bytes, uint32_t rx_block_bytes, uint8_t channels);
#endif
void wave_player_dump_stack(void);
#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_set_playback_callback(wave_player_playback_frame_cb_t cb, void *user_data);
#endif
/* Discard queued source PCM. DMA already scheduled may play for two blocks. */
#if !defined(CONFIG_BSP_AUDIO_PCM)
void wave_player_flush(void);
#endif

#if WAVE_PLAYER_ENABLE_REC
#if !defined(CONFIG_BSP_AUDIO_PCM)
/* Optional application hook before legacy capture DMA starts. The format is final;
 * storage preparation may block, but must not call player controls. */
void wave_player_rec_prepare(uint32_t sample_rate_hz, uint8_t channels);
#endif

#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_rec_start(uint32_t duration_ms, uint32_t sample_rate_hz, uint8_t channels);
int wave_player_rec_stop(void);
#endif
/* Export MIC-mask mono from the optional all-slot recording ring.
 * Slot playback reads the original samples without mixing. */
#if !defined(CONFIG_BSP_AUDIO_PCM)
int wave_player_rec_get_mono(int16_t *dst, uint32_t max_samples, uint32_t *out_samples);
int wave_player_rec_set_callback(wave_player_rec_cb_t cb, void *user_data);
int wave_player_rec_set_stop_callback(wave_player_rec_stop_cb_t cb, void *user_data);
int wave_record_enable(bool enable);
bool wave_record_is_enabled(void);
#endif

#endif

#endif

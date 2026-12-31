/* Run the production player loop with deterministic DMA/owner scheduling.
 * Exercise buffered startup and steady-state DMA refills. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WAVE_PLAYER_ENABLE_RESAMPLE 0
#define WAVE_PLAYER_ENABLE_REC 0
#define WAVE_PLAYER_TX_DONE_NOTIFY_BIT 1
#define WAVE_PLAYER_TX_QUEUE_BLOCKS    3U
#define WAVE_PLAYER_TX_PCM_BYTES_MAX   (640U * sizeof(int16_t))
#define portMAX_DELAY UINT32_MAX
#define pdMS_TO_TICKS(x) (x)
#define pdTRUE 1
#define WAVE_PLAYER_DIAG_TX_SEM_TAKE() ((void)0)
#define WAVE_PLAYER_DIAG_TX_FILL() ((void)0)
/* A diagnostic reset must not affect the functional DMA sequence. */
typedef struct { int unused; } Ring_Buffer_Type;
typedef struct {
    Ring_Buffer_Type *wave_rb;
    void *sem_wave_rb_space, *sem_tx_dma_done;
    uint32_t src_sample_rate_hz, output_sample_rate_hz, tx_block_bytes, logical_tx_block_bytes;
    uint8_t src_channels, out_channels;
    int16_t *pcm_ping, *pcm_pong;
    void (*pcm_fill)(int16_t *, const int16_t *, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*audio_stop)(void);
} wave_player_cfg_t;
static struct {
    int16_t pcm_ping[640], pcm_pong[640];
    bool stop, io_started, playback_primed, startup_buffered, playback_eos, drain_fence_valid;
    uint32_t drain_start_completion, drain_periods;
    void *wave_task, *dma_ch_tx, *sem_wave_rb_space;
    unsigned tx_ready;
    uint32_t tx_queue_epoch;
    volatile uint32_t tx_dma_completions;
} g_audio;
static volatile uint32_t playback_flush_epoch;
static void (*playback_frame_cb)(const int16_t *,uint32_t,uint32_t,uint8_t,void *);
static void *playback_frame_user_data;
static unsigned fill_count, wakes, unsafe_writes, active, prepared;
static bool buffered_start, short_source;
static uint32_t queued, valid_samples, source_waits, starts, underruns;
static unsigned reference_wait_calls;
static bool reference_wait_continue = true;
static uint32_t block_bytes;
typedef struct {unsigned physical, irqs;} completion_t;
static const completion_t *schedule;
static unsigned schedule_count;
static bool short_eof;
static unsigned ring_bytes;
static unsigned critical_depth;
static unsigned terminal_publications;
static unsigned next_owner;
static void test_enter_critical(void)
{
    assert(critical_depth == 0);
    critical_depth = 1;
}

static void test_exit_critical(void)
{
    assert(critical_depth == 1);
    critical_depth = 0;
    if (g_audio.wave_task == NULL) {
        assert(!g_audio.stop);
        terminal_publications++;
        /* A higher-priority owner can claim and stop immediately on handoff. */
        g_audio.wave_task = &next_owner;
        g_audio.stop = true;
    }
}

#define taskENTER_CRITICAL() test_enter_critical()
#define taskEXIT_CRITICAL()  test_exit_critical()
static void *pvPortMalloc(size_t n) { return malloc(n); }
static void vPortFree(void *p) { free(p); }
static void vTaskDelete(void *p)
{
    assert(p == NULL && critical_depth == 0 && terminal_publications == 1);
    assert(g_audio.wave_task == &next_owner && g_audio.stop);
}
static uint32_t Ring_Buffer_Get_Length(Ring_Buffer_Type *p)
{
    (void)p;
    return buffered_start ? queued : ring_bytes;
}
static uint32_t Ring_Buffer_Get_Size(Ring_Buffer_Type *p) { (void)p;return 5120; }
static void xSemaphoreGive(void *p) { (void)p; }
static void vTaskDelay(uint32_t ticks)
{
    assert(ticks == 1 && buffered_start && !short_source && !queued);
    ++source_waits;
    queued = 320;
}
static void wave_player_diag_poll_playback_hw_xrun(void) {}
static void wave_player_diag_note_source_underrun(bool r,uint32_t a,uint32_t b,uint32_t c,uint32_t d,uint32_t e,uint32_t f)
{
    (void)r;
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)e;
    (void)f;
    ++underruns;
}
static uint32_t rb_read_block_aligned(Ring_Buffer_Type *p,uint8_t *dst,uint32_t bytes,uint32_t frame)
{
    (void)p;assert(frame==2);
    ++prepared;
    uint32_t available = Ring_Buffer_Get_Length(p);
    uint32_t actual = available < bytes ? available : bytes;
    if (buffered_start) {
        queued -= actual;
    } else if (short_eof) {
        ring_bytes -= actual;
    }
    valid_samples = actual / frame;
    for (unsigned i = 0; i < bytes / 2; ++i) {
        ((int16_t *)dst)[i] = i < valid_samples ? (int16_t)prepared : 0;
    }
    return actual;
}
static int xTaskNotifyWait(uint32_t a,uint32_t b,void *p,uint32_t timeout)
{
    (void)a;(void)b;(void)p;assert(timeout==portMAX_DELAY);
    assert(wakes<schedule_count);
    active ^= schedule[wakes].physical & 1;
    g_audio.tx_dma_completions += schedule[wakes].irqs;
    ++wakes;
    return pdTRUE;
}
static int16_t *wave_player_tx_queue_acquire(void)
{
    assert(g_audio.tx_ready == 2);
    if (wakes == fill_count - 2U) {
        return NULL;
    }
    return active ? g_audio.pcm_ping : g_audio.pcm_pong;
}

static bool wave_player_tx_queue_submit(uint32_t epoch)
{
    assert(epoch == playback_flush_epoch);
    return true;
}

static void bflb_dma_channel_stop(void *dev)
{
    (void)dev;
}
static void bflb_dma_channel_tcint_clear(void *dev)
{
    (void)dev;
}
static void bflb_dma_channel_start(void *dev)
{
    (void)dev;
}
static void wave_player_tx_reset(unsigned primed)
{
    assert(primed == 0);
}

static void fill_pcm(int16_t *dst,const int16_t *src,uint32_t src_bytes,uint32_t src_ch,uint32_t out_ch,uint32_t tx_bytes)
{
    assert(src_bytes==320 && src_ch==1 && out_ch==2 && tx_bytes==block_bytes);
    for (unsigned i = 0; i < src_bytes / 2; i++)
        assert(src[i] == (i < valid_samples ? (int16_t)prepared : 0));
    if(fill_count>=2 && dst==(active?g_audio.pcm_pong:g_audio.pcm_ping))unsafe_writes++;
    ++fill_count;
    if(fill_count==schedule_count+2)g_audio.stop=true;
}
static void audio_stop(void) {}
static __attribute__((unused)) bool audio_pcm_player_wait_reference(void)
{
    assert(fill_count == 0 && wakes == 0);
    ++reference_wait_calls;
    return reference_wait_continue;
}
static void audio_pcm_player_started(void)
{
    if (buffered_start) {
        assert(fill_count == 2 && wakes == 0);
        assert(short_source ? queued == 0 : queued >= 320);
    }
    ++starts;
}
static void audio_pcm_player_failed(void)
{
    if (!reference_wait_continue) {
        assert(!g_audio.stop);
    }
}
static void audio_pcm_prepare_playback(int16_t *samples, size_t bytes)
{
    (void)samples;
    (void)bytes;
}
#include "wave_player_loop_under_test.h"
static unsigned run(const completion_t *events, unsigned count, unsigned slots)
{
    memset(&g_audio,0,sizeof(g_audio));
    fill_count=wakes=unsafe_writes=active=prepared=0;
    g_audio.startup_buffered = buffered_start;
    queued = short_source ? 100U : 0U;
    source_waits = starts = underruns = 0;
    reference_wait_calls = 0;
    critical_depth = terminal_publications = 0;
    schedule = events;
    schedule_count = count;
    block_bytes = 160 * slots * 2;
    Ring_Buffer_Type rb={0};
    wave_player_cfg_t cfg={
        .wave_rb=&rb,.sem_tx_dma_done=&rb,.src_sample_rate_hz=8000,.output_sample_rate_hz=8000,
        .tx_block_bytes=block_bytes,.logical_tx_block_bytes=640,.src_channels=1,.out_channels=2,
        .pcm_ping=g_audio.pcm_ping,.pcm_pong=g_audio.pcm_pong,.pcm_fill=fill_pcm,.audio_stop=audio_stop,
    };
    g_audio.wave_task = &cfg;
    g_audio.playback_eos = short_eof || short_source;
    ring_bytes = short_eof ? 4 : 320;
    audio_pcm_playback_task(&cfg);
    assert(terminal_publications == 1 && critical_depth == 0);
    assert(g_audio.wave_task == &next_owner && g_audio.stop);
    assert(reference_wait_calls == 1);
    if (!reference_wait_continue) {
        assert(wakes == 0 && fill_count == 0);
        return 0;
    }
    assert(wakes==count && fill_count==count+2);
    if (buffered_start) {
        assert(starts == 1 && underruns == 0);
        if (short_source) {
            assert(source_waits == 0 && g_audio.drain_fence_valid);
            assert(g_audio.drain_periods == 6);
        } else {
            assert(source_waits == count + 2);
        }
    }
    return unsafe_writes;
}
int main(void)
{
    const completion_t normal[]={{1,1},{1,1},{1,1},{1,1}};
    const completion_t merged[]={{1,1},{2,2},{1,1},{1,1}};
    const completion_t masked_irq[]={{1,1},{2,1},{1,1},{1,1}};
    for(unsigned slots=2;slots<=4;slots+=2){
        assert(run(normal, 4, slots) == 0);
        assert(run(merged, 4, slots) == 0);
        assert(run(masked_irq, 4, slots) == 0);
    }
    short_eof = true;
    assert(run(normal, 4, 2) == 0);
    assert(g_audio.drain_fence_valid && g_audio.drain_start_completion == 1 && g_audio.drain_periods == 6);
    assert(g_audio.tx_dma_completions == 4);
    short_eof = false;
    buffered_start = true;
    assert(run(normal, 4, 2) == 0);
    short_source = true;
    assert(run(normal, 4, 2) == 0);
    buffered_start = short_source = false;
    printf("Buffered priming, producer wait and short EOF drain passed\n");
    reference_wait_continue = false;
    assert(run(normal, 4, 2) == 0);
}

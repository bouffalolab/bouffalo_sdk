#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <FreeRTOS.h>
#include <task.h>

#include "at_bredr_internal.h"
#include "at_fs.h"
#include "at_main.h"
#include "at_net_main.h"
#include "at_pal.h"
#include "l2cap.h"
#include "a2dp.h"
#include "avrcp.h"
#undef K_FOREVER
#undef K_MSEC
#include "https_client.h"
#include "pvmp3dec/pvmp3decoder_api.h"
#include "speex/speex_resampler.h"

extern uint8_t bt_a2dp_get_player_status(void);

#define A2DP_FLASH_PREFIX         "flash://spiffs/"
#define A2DP_PCM_RATE             44100
#define A2DP_PCM_BLOCK_BYTES      512
#define A2DP_SBC_FRAMES_PER_PKT   5
#define A2DP_MP3_MAX_SAMPLES      (1152 * 2)
#define A2DP_HTTP_TIMEOUT_MS      30000
#define A2DP_HTTP_PAUSE_GRACE_MS  2000
#define A2DP_SOURCE_STACK_WORDS   2048
#define A2DP_STREAM_TIMEOUT_MS    5000

enum a2dp_source_control {
    SOURCE_CONTROL_STOP = 0,
    SOURCE_CONTROL_PLAY = 1,
    SOURCE_CONTROL_PAUSE = 2,
};

enum playback_state {
    PLAYBACK_STOPPED,
    PLAYBACK_PLAYING,
    PLAYBACK_PAUSED,
};

struct a2dp_playback {
    struct bt_conn *conn;
    char url[AT_CMD_MAX_LEN];
    tPVMP3DecoderExternal decoder;
    void *decoder_memory;
    SpeexResamplerState *resampler;
    unsigned sample_rate;
    size_t input_length;
    size_t tag_remaining;
    bool initial;
    bool decoded;
    bool suspended;
    size_t pcm_used;
    unsigned packet_frames;
    uint8_t input[2048];
    int16_t samples[A2DP_MP3_MAX_SAMPLES];

    uint64_t http_received;
    uint64_t http_offset;
    uint64_t http_skip;
    bool http_ok;
    bool http_paused;
    int http_error;
    bool header_is_value;
    size_t header_length;
    size_t range_length;
    char header[16];
    char content_range[86];
};

static enum playback_state playback_state;
static struct a2dp_playback *active_playback;
static StaticTask_t playback_task_storage;
static StackType_t playback_task_stack[A2DP_SOURCE_STACK_WORDS];
static TaskHandle_t playback_task;

/* The encoder owns the last submitted block until the next submission.
 * Keep both blocks alive across stop, disconnect and role changes.
 */
static int16_t pcm_blocks[2][A2DP_PCM_BLOCK_BYTES / sizeof(int16_t)];
static unsigned pcm_slot;

bool at_bredr_a2dp_source_url_valid(const char *url)
{
    if (!strncmp(url, A2DP_FLASH_PREFIX, sizeof(A2DP_FLASH_PREFIX) - 1)) {
        const char *path = url + sizeof(A2DP_FLASH_PREFIX) - 1;
        return *path && strlen(path) <= AT_FILE_NAME_MAX;
    }
    size_t scheme_length = !strncmp(url, "https://", 8) ? 8 :
                           !strncmp(url, "http://", 7) ? 7 : 0;
    return scheme_length && url[scheme_length] &&
           url[scheme_length] != '/' && strpbrk(url, "\r\n\t \"") == NULL;
}

static enum playback_state a2dp_playback_state(void)
{
    taskENTER_CRITICAL();
    enum playback_state state = playback_state;
    taskEXIT_CRITICAL();
    return state;
}

void at_bredr_a2dp_source_stop(void)
{
    taskENTER_CRITICAL();
    playback_state = PLAYBACK_STOPPED;
    taskEXIT_CRITICAL();
}

void at_bredr_a2dp_source_handle_avrcp_key(uint8_t key_state, uint8_t key)
{
    if (key_state != PASTHR_STATE_RELEASED ||
        (key != AVRCP_KEY_PLAY && key != AVRCP_KEY_PAUSE)) {
        return;
    }

    /* Let the playback task send AVDTP commands outside the RX callback. */
    taskENTER_CRITICAL();
    if (playback_state != PLAYBACK_STOPPED) {
        playback_state = key == AVRCP_KEY_PLAY ? PLAYBACK_PLAYING : PLAYBACK_PAUSED;
    }
    taskEXIT_CRITICAL();
}

static int a2dp_start_stream(struct a2dp_playback *playback)
{
    uint64_t deadline = at_current_ms_get() + A2DP_STREAM_TIMEOUT_MS;
    bool requested = false;

    while (a2dp_playback_state() != PLAYBACK_STOPPED) {
        if (a2dp_playback_state() == PLAYBACK_PAUSED) {
            deadline = at_current_ms_get() + A2DP_STREAM_TIMEOUT_MS;
            vTaskDelay(pdMS_TO_TICKS(20) + 1);
            continue;
        }
        uint16_t mtu;
        if (!bt_a2dp_get_media_tx_mtu(playback->conn, &mtu) && mtu) {
            if (bt_a2dp_get_player_status() == PLAY_STATUS_PLAYING) {
                playback->suspended = false;
                avrcp_set_playback_status(PLAY_STATUS_PLAYING);
                return 0;
            }
            if (!requested) {
                requested = bt_stream_resume(playback->conn) == 0;
            }
        }
        if (at_current_ms_get() >= deadline) {
            return -ETIMEDOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(20) + 1);
    }
    return -ECANCELED;
}

/* Wait on the audio task so a paused or slow source does not block the AT task.
 * A long pause releases the HTTP connection at the next body callback.
 */
static int a2dp_wait_playing(struct a2dp_playback *playback, bool in_http_body)
{
    uint64_t deadline = at_current_ms_get() + A2DP_HTTP_PAUSE_GRACE_MS;
    while (a2dp_playback_state() == PLAYBACK_PAUSED) {
        if (!playback->suspended &&
            bt_a2dp_get_player_status() == PLAY_STATUS_PLAYING &&
            !bt_stream_suspend(playback->conn)) {
            playback->suspended = true;
            playback->packet_frames = 0;
            avrcp_set_playback_status(PLAY_STATUS_PAUSED);
        }
        if (in_http_body && at_current_ms_get() >= deadline) {
            return -EINTR;
        }
        vTaskDelay(pdMS_TO_TICKS(20) + 1);
    }
    if (a2dp_playback_state() == PLAYBACK_STOPPED) {
        return -ECANCELED;
    }
    return playback->suspended ? a2dp_start_stream(playback) : 0;
}

static int a2dp_submit_pcm(struct a2dp_playback *playback)
{
    /* The audio task may wait for the encoder to consume the previous block. */
    if (a2dp_playback_state() == PLAYBACK_STOPPED) {
        return -ECANCELED;
    }
    int err = bt_a2dp_send_media(pcm_blocks[pcm_slot], A2DP_PCM_BLOCK_BYTES);
    if (!err) {
        pcm_slot ^= 1;
        playback->pcm_used = 0;
        playback->packet_frames = (playback->packet_frames + 1) % A2DP_SBC_FRAMES_PER_PKT;
    }
    return err;
}

static int a2dp_write_pcm(struct a2dp_playback *playback, const int16_t *samples, size_t count)
{
    while (count) {
        size_t room = sizeof(pcm_blocks[0]) / sizeof(int16_t) - playback->pcm_used;
        size_t copy = count < room ? count : room;
        memcpy(&pcm_blocks[pcm_slot][playback->pcm_used], samples, copy * sizeof(*samples));
        playback->pcm_used += copy;
        samples += copy;
        count -= copy;
        if (copy == room) {
            int err = a2dp_submit_pcm(playback);
            if (err) {
                return err;
            }
        }
    }
    return 0;
}

static int a2dp_resample_pcm(struct a2dp_playback *playback)
{
    tPVMP3DecoderExternal *decoder = &playback->decoder;
    unsigned channels = decoder->num_channels;
    unsigned rate = decoder->samplingRate;
    size_t count = decoder->outputFrameSize;

    if (channels == 1) {
        for (size_t i = count; i > 0; --i) {
            int16_t sample = playback->samples[i - 1];
            playback->samples[2 * i - 2] = sample;
            playback->samples[2 * i - 1] = sample;
        }
        count *= 2;
    }
    if (rate == A2DP_PCM_RATE) {
        return a2dp_write_pcm(playback, playback->samples, count);
    }
    if (!playback->resampler) {
        int err;
        playback->resampler = speex_resampler_init(2, rate, A2DP_PCM_RATE, 3, &err);
        if (!playback->resampler) {
            return -ENOMEM;
        }
        playback->sample_rate = rate;
        speex_resampler_skip_zeros(playback->resampler);
    } else if (playback->sample_rate != rate) {
        if (speex_resampler_set_rate(playback->resampler, rate, A2DP_PCM_RATE)) {
            return -EINVAL;
        }
        playback->sample_rate = rate;
    }

    int16_t output[A2DP_PCM_BLOCK_BYTES / sizeof(int16_t)];
    for (size_t offset = 0; offset < count;) {
        spx_uint32_t input_frames = (count - offset) / 2;
        spx_uint32_t output_frames = sizeof(output) / (2 * sizeof(int16_t));
        int err = speex_resampler_process_interleaved_int(playback->resampler,
                         playback->samples + offset, &input_frames, output, &output_frames);
        if (err || (!input_frames && !output_frames)) {
            return -EIO;
        }
        err = a2dp_write_pcm(playback, output, output_frames * 2);
        if (err) {
            return err;
        }
        offset += input_frames * 2;
    }
    return 0;
}

static size_t a2dp_mp3_frame_length(const uint8_t *header)
{
    static const unsigned rates[] = { 44100, 48000, 32000 };
    static const uint16_t mpeg1[] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
    static const uint16_t mpeg2[] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 };
    unsigned version = (header[1] >> 3) & 3;
    unsigned rate_index = (header[2] >> 2) & 3;
    unsigned bitrate_index = header[2] >> 4;

    if (header[0] != 0xff || (header[1] & 0xe6) != 0xe2 || version == 1 ||
        rate_index == 3 || bitrate_index == 0 || bitrate_index == 15) {
        return 0;
    }
    unsigned rate = rates[rate_index] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
    unsigned bytes = version == 3 ? 144000 * mpeg1[bitrate_index] / rate :
                                    72000 * mpeg2[bitrate_index] / rate;
    return bytes + ((header[2] >> 1) & 1);
}

static int a2dp_decode_input(struct a2dp_playback *playback)
{
    size_t used = 0;
    size_t available = playback->input_length;

    if (playback->initial && available >= 10) {
        playback->initial = false;
        if (!memcmp(playback->input, "ID3", 3)) {
            for (unsigned i = 6; i < 10; ++i) {
                playback->tag_remaining = (playback->tag_remaining << 7) | (playback->input[i] & 0x7f);
            }
            playback->tag_remaining += 10 + ((playback->input[5] & 0x10) ? 10 : 0);
        }
    }
    if (playback->tag_remaining) {
        used = available < playback->tag_remaining ? available : playback->tag_remaining;
        playback->tag_remaining -= used;
    }
    while (available - used >= 4 && !playback->initial) {
        size_t frame_length = a2dp_mp3_frame_length(playback->input + used);
        if (!frame_length) {
            ++used;
            continue;
        }
        if (frame_length > available - used) {
            break;
        }
        tPVMP3DecoderExternal *decoder = &playback->decoder;
        decoder->pInputBuffer = playback->input + used;
        decoder->inputBufferCurrentLength = frame_length;
        decoder->inputBufferUsedLength = 0;
        decoder->outputFrameSize = A2DP_MP3_MAX_SAMPLES;
        ERROR_CODE status = pvmp3_framedecoder(decoder, playback->decoder_memory);
        used += frame_length;
        if (status == NO_DECODING_ERROR && decoder->outputFrameSize > 0) {
            int err = a2dp_resample_pcm(playback);
            if (err) {
                return err;
            }
            playback->decoded = true;
        }
        if (a2dp_playback_state() == PLAYBACK_STOPPED) {
            return -ECANCELED;
        }
    }
    playback->input_length -= used;
    memmove(playback->input, playback->input + used, playback->input_length);
    return 0;
}

static struct a2dp_playback *a2dp_http_playback(struct http_parser *parser)
{
    struct http_request *request = CONTAINER_OF(parser, struct http_request, internal.parser);
    return request->internal.user_data;
}

static int a2dp_http_header(struct http_parser *parser, const char *data, size_t length)
{
    struct a2dp_playback *playback = a2dp_http_playback(parser);
    if (playback->header_is_value) {
        playback->header_length = 0;
        playback->header_is_value = false;
    }
    size_t room = sizeof(playback->header) - playback->header_length;
    size_t copy = length < room ? length : room;
    memcpy(playback->header + playback->header_length, data, copy);
    playback->header_length += copy;
    return 0;
}

static int a2dp_http_value(struct http_parser *parser, const char *data, size_t length)
{
    struct a2dp_playback *playback = a2dp_http_playback(parser);
    if (playback->header_length == sizeof("Content-Range") - 1 &&
        !strncasecmp(playback->header, "Content-Range", playback->header_length)) {
        if (!playback->header_is_value) {
            playback->range_length = 0;
        }
        size_t room = sizeof(playback->content_range) - playback->range_length - 1;
        size_t copy = length < room ? length : room;
        memcpy(playback->content_range + playback->range_length, data, copy);
        playback->range_length += copy;
        playback->content_range[playback->range_length] = '\0';
    }
    playback->header_is_value = true;
    return 0;
}

static int a2dp_http_headers_done(struct http_parser *parser)
{
    struct a2dp_playback *playback = a2dp_http_playback(parser);
    if (parser->status_code == 200) {
        /* A server can return the entire file in response to a Range request. */
        playback->http_skip = playback->http_offset;
        playback->http_ok = true;
    } else if (parser->status_code == 206) {
        uint64_t start;
        uint64_t end;
        playback->http_ok = sscanf(playback->content_range, "bytes %" SCNu64 "-%" SCNu64, &start, &end) == 2 &&
                            start == playback->http_offset && end >= start;
    }
    if (!playback->http_ok) {
        playback->http_error = -EIO;
    }
    return 0;
}

static int a2dp_http_body(struct http_parser *parser, const char *data, size_t length)
{
    struct a2dp_playback *playback = a2dp_http_playback(parser);
    if (!playback->http_ok || playback->http_error || playback->http_paused) {
        return 0;
    }
    if (playback->http_skip) {
        size_t skip = length < playback->http_skip ? length : playback->http_skip;
        playback->http_skip -= skip;
        data += skip;
        length -= skip;
    }

    while (length) {
        int err = a2dp_wait_playing(playback, true);
        if (err) {
            playback->http_paused = err == -EINTR;
            playback->http_error = playback->http_paused ? 0 : err;
            break;
        }
        size_t room = sizeof(playback->input) - playback->input_length;
        size_t bytes = length < room ? length : room;
        memcpy(playback->input + playback->input_length, data, bytes);
        playback->input_length += bytes;
        playback->http_received += bytes;
        data += bytes;
        length -= bytes;
        playback->http_error = a2dp_decode_input(playback);
        if (playback->http_error) {
            break;
        }
    }
    return 0;
}

static int a2dp_http_cancel(void *user_data)
{
    struct a2dp_playback *playback = user_data;
    return playback->http_paused || playback->http_error ||
           a2dp_playback_state() == PLAYBACK_STOPPED;
}

static void a2dp_http_response(struct http_response *response, enum http_final_call final, void *user_data)
{
    (void)response;
    (void)final;
    (void)user_data;
}

static int a2dp_read_http(struct a2dp_playback *playback)
{
    static const struct http_parser_settings callbacks = {
        .on_header_field = a2dp_http_header,
        .on_header_value = a2dp_http_value,
        .on_headers_complete = a2dp_http_headers_done,
        .on_body = a2dp_http_body,
    };
    char range[48];
    const char *headers[] = { range, NULL };
    struct https_client_request request = {
        .method = HTTP_GET,
        .protocol = "HTTP/1.1",
        .url = playback->url,
        .http_cb = &callbacks,
        .response = a2dp_http_response,
        .cancel = a2dp_http_cancel,
    };
    int err;
    do {
        err = a2dp_wait_playing(playback, false);
        if (err) {
            break;
        }
        playback->http_offset = playback->http_received;
        playback->http_skip = 0;
        playback->http_ok = false;
        playback->http_paused = false;
        playback->http_error = 0;
        playback->header_length = 0;
        playback->range_length = 0;
        playback->header_is_value = false;
        playback->content_range[0] = '\0';
        snprintf(range, sizeof(range), "Range: bytes=%" PRIu64 "-\r\n",
                 playback->http_offset);
        request.optional_headers = playback->http_offset ? headers : NULL;
        err = https_client_request(&request, A2DP_HTTP_TIMEOUT_MS, playback);
        if (playback->http_error) {
            return playback->http_error;
        }
        if (err == -ETIMEDOUT && playback->http_received > playback->http_offset) {
            continue;
        }
        if (!playback->http_paused) {
            return err < 0 ? err : (playback->http_ok && !playback->http_skip ? 0 : -EIO);
        }
    } while (a2dp_playback_state() != PLAYBACK_STOPPED);
    return err;
}

static int a2dp_read_flash(struct a2dp_playback *playback)
{
    /* Keep the slash separating the mount name from the filesystem path. */
    int fd = at_fs_open(playback->url + sizeof(A2DP_FLASH_PREFIX) - 2, O_RDONLY);
    if (fd < 0) {
        return -ENOENT;
    }

    int err;
    while (!(err = a2dp_wait_playing(playback, false))) {
        size_t room = sizeof(playback->input) - playback->input_length;
        size_t bytes = at_fs_read(fd, playback->input + playback->input_length, room);
        if (!bytes || bytes > room) {
            err = bytes ? -EIO : 0;
            break;
        }
        playback->input_length += bytes;
        err = a2dp_decode_input(playback);
        if (err) {
            break;
        }
    }
    at_fs_close(fd);
    return err;
}

static void a2dp_finish_pcm(struct a2dp_playback *playback)
{
    static const int16_t silence[A2DP_PCM_BLOCK_BYTES / sizeof(int16_t)];
    if (playback->pcm_used &&
        a2dp_write_pcm(playback, silence, sizeof(silence) / sizeof(int16_t) - playback->pcm_used)) {
        return;
    }
    while (playback->packet_frames) {
        if (a2dp_write_pcm(playback, silence, sizeof(silence) / sizeof(int16_t))) {
            return;
        }
    }
    /* Give the last complete packet to the encoder before suspending. */
    a2dp_write_pcm(playback, silence, sizeof(silence) / sizeof(int16_t));
}

static void a2dp_play_source(struct a2dp_playback *playback)
{
    playback->decoder_memory = at_malloc(pvmp3_decoderMemRequirements());
    int err = -ENOMEM;
    if (playback->decoder_memory) {
        playback->initial = true;
        playback->decoder.equalizerType = flat;
        playback->decoder.pOutputBuffer = playback->samples;
        pvmp3_InitDecoder(&playback->decoder, playback->decoder_memory);
        playback->suspended = true;
        err = a2dp_wait_playing(playback, false);
        if (!err) {
            err = !strncmp(playback->url, A2DP_FLASH_PREFIX, sizeof(A2DP_FLASH_PREFIX) - 1) ?
                  a2dp_read_flash(playback) : a2dp_read_http(playback);
        }
        if (!err) {
            if (playback->decoded) {
                a2dp_finish_pcm(playback);
            } else {
                err = -EILSEQ;
            }
        }
        at_free(playback->decoder_memory);
    }
    if (playback->resampler) {
        speex_resampler_destroy(playback->resampler);
    }
    if (err && a2dp_playback_state() != PLAYBACK_STOPPED) {
        printf("A2DP audio source failed (%d)\r\n", err);
    }

    taskENTER_CRITICAL();
    bool suspend = playback_state != PLAYBACK_STOPPED &&
                   bt_a2dp_get_player_status() == PLAY_STATUS_PLAYING;
    taskEXIT_CRITICAL();
    if (suspend) {
        bt_stream_suspend(playback->conn);
    }
    avrcp_set_playback_status(PLAY_STATUS_STOPPED);
    bt_conn_unref(playback->conn);
    taskENTER_CRITICAL();
    playback_state = PLAYBACK_STOPPED;
    active_playback = NULL;
    taskEXIT_CRITICAL();
    at_free(playback);
}

static void a2dp_playback_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        a2dp_play_source(active_playback);
    }
}

int at_bredr_a2dp_source_control(struct bt_conn *conn, int control, const char *url)
{
    if (control == SOURCE_CONTROL_STOP) {
        at_bredr_a2dp_source_stop();
        if (bt_a2dp_get_player_status() == PLAY_STATUS_PLAYING) {
            return bt_stream_suspend(conn);
        }
        return 0;
    }
    if (control != SOURCE_CONTROL_PLAY && control != SOURCE_CONTROL_PAUSE) {
        return -EINVAL;
    }

    taskENTER_CRITICAL();
    enum playback_state state = playback_state;
    bool pending = active_playback != NULL;
    if (state != PLAYBACK_STOPPED) {
        playback_state = control == SOURCE_CONTROL_PLAY ? PLAYBACK_PLAYING : PLAYBACK_PAUSED;
    }
    taskEXIT_CRITICAL();
    if (state != PLAYBACK_STOPPED) {
        return 0;
    }
    if (pending || control == SOURCE_CONTROL_PAUSE || !url[0]) {
        return -EINVAL;
    }

    struct a2dp_playback *playback = at_calloc(1, sizeof(*playback));
    if (!playback) {
        return -ENOMEM;
    }
    playback->conn = bt_conn_ref(conn);
    strcpy(playback->url, url);
    taskENTER_CRITICAL();
    playback_state = PLAYBACK_PLAYING;
    active_playback = playback;
    taskEXIT_CRITICAL();

    if (!playback_task) {
        playback_task = xTaskCreateStatic(a2dp_playback_task, "at_a2dp_mp3",
                                         A2DP_SOURCE_STACK_WORDS, NULL, 5,
                                         playback_task_stack, &playback_task_storage);
    }
    xTaskNotifyGive(playback_task);
    return 0;
}

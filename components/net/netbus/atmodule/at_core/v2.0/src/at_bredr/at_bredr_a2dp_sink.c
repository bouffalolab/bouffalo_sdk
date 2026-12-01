#include <stdint.h>

#include "at_bredr_internal.h"
#include "oi_codec_sbc.h"
#include "wave_player.h"

static bool sink_initialized;
static OI_CODEC_SBC_DECODER_CONTEXT sink_decoder;
static uint32_t sink_decoder_storage[CODEC_DATA_WORDS(SBC_MAX_CHANNELS, SBC_CODEC_FAST_FILTER_BUFFERS)];
static int16_t sink_samples[128 * SBC_MAX_CHANNELS];

int at_bredr_a2dp_sink_init(void)
{
    if (sink_initialized) {
        return 0;
    }
    const wave_player_hw_cfg_t config = {
        .i2s_dev_name = "i2s0",
        .i2c_dev_name = "i2c0",
    };
    int err = wave_player_init(&config);
    sink_initialized = err == 0;
    return err;
}

int sbc2pcm_decode_init(void)
{
    return OI_CODEC_SBC_DecoderReset(&sink_decoder, sink_decoder_storage,
                                    sizeof(sink_decoder_storage), 2, 2, false, false);
}

void *sbc2pcm_player_open(int mode, int sample_rate, int channels, int format)
{
    if (!sink_initialized || (channels != 1 && channels != 2) || sbc2pcm_decode_init()) {
        return NULL;
    }
    uint32_t block_bytes = AUDIO_OUT_SAMPLES * channels * sizeof(int16_t);
    wave_player_config(sample_rate, block_bytes, block_bytes, channels);
    return &sink_decoder;
}

int sbc2pcm_player_start(void *handle)
{
    return handle ? wave_player_start() : -1;
}

int sbc2pcm_player_write(void *handle, const void *buffer, unsigned int size)
{
    const OI_BYTE *data = buffer;
    OI_UINT32 remaining = size;
    while (handle && remaining) {
        OI_UINT32 pcm_bytes = sizeof(sink_samples);
        OI_UINT32 before = remaining;
        OI_STATUS status = OI_CODEC_SBC_DecodeFrame(&sink_decoder, &data, &remaining,
                                                    sink_samples, &pcm_bytes);
        if (!OI_SUCCESS(status) || remaining >= before) {
            break;
        }
        wave_player_feed((uint8_t *)sink_samples, pcm_bytes);
    }
    return size;
}

int sbc2pcm_player_stop(void *handle)
{
    return handle ? wave_player_stop() : -1;
}

void sbc2pcm_player_close(void *handle)
{
    (void)handle;
}

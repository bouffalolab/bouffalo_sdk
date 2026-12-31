#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <opus/opus.h>
#include <speex/speex.h>
#include <speex/speex_resampler.h>
#include <sonic.h>
#include <fvad.h>

/* Deterministic 500 Hz triangle, with an integral number of periods per frame. */
static void make_tone(int16_t *pcm, int count, int rate)
{
    int period = rate / 500;
    for (int i = 0; i < count; ++i) {
        int phase = i % period;
        pcm[i] = 12000 - 48000 * abs(phase - period / 2) / period;
    }
}

/* Ignore startup delay and check level and frequency on the settled signal. */
static int has_tone(const int16_t *pcm, int count, int rate)
{
    int crossings = 0;
    int peak = 0;
    int expected = count * 500 / rate;
    for (int i = 1; i < count; ++i) {
        if (pcm[i - 1] <= 0 && pcm[i] > 0) {
            ++crossings;
        }
        if (pcm[i] > peak) {
            peak = pcm[i];
        }
    }
    return peak > 1000 && abs(crossings - expected) <= 2;
}

static int opus_round_trip(int rate, int application)
{
    const int frame = rate / 50; /* 20 ms */
    int result = 0, err;
    int16_t pcm[960], decoded[960];
    unsigned char packet[512];
    OpusEncoder *encoder = opus_encoder_create(rate, 1, application, &err);
    if (!encoder) {
        return __LINE__;
    }
    OpusDecoder *decoder = opus_decoder_create(rate, 1, &err);
    if (!decoder) {
        opus_encoder_destroy(encoder);
        return __LINE__;
    }
    make_tone(pcm, frame, rate);
    for (int i = 0; i < 6; ++i) {
        int bytes = opus_encode(encoder, pcm, frame, packet, sizeof(packet));
        if (bytes <= 0 || opus_decode(decoder, packet, bytes, decoded, frame, 0) != frame ||
            (i >= 3 && !has_tone(decoded, frame, rate))) {
            result = __LINE__;
            break;
        }
    }
    opus_decoder_destroy(decoder);
    opus_encoder_destroy(encoder);
    return result;
}

int test_opus(void)
{
    static const int rates[] = { 8000, 12000, 16000, 24000, 48000 };
    static const int apps[] = { OPUS_APPLICATION_AUDIO, OPUS_APPLICATION_VOIP,
                                OPUS_APPLICATION_RESTRICTED_LOWDELAY };
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
        for (unsigned j = 0; j < sizeof(apps) / sizeof(apps[0]); ++j) {
            int result = opus_round_trip(rates[i], apps[j]);
            if (result) {
                printf("[codecs] Opus rate=%d app=%d\r\n", rates[i], apps[j]);
                return result;
            }
        }
    }
    return 0;
}

static int speex_round_trip(const SpeexMode *mode, int rate)
{
    SpeexBits bits;
    char packet[256];
    int16_t pcm[640], decoded[640];
    int result = 0, frame = 0;
    void *encoder = speex_encoder_init(mode);
    if (!encoder) {
        return __LINE__;
    }
    void *decoder = speex_decoder_init(mode);
    if (!decoder) {
        speex_encoder_destroy(encoder);
        return __LINE__;
    }
    speex_bits_init(&bits);
    if (speex_encoder_ctl(encoder, SPEEX_GET_FRAME_SIZE, &frame) != 0 || frame != rate / 50) {
        result = __LINE__;
        goto done;
    }
    for (int i = 0; i < 6; ++i) {
        make_tone(pcm, frame, rate);
        speex_bits_reset(&bits);
        if (speex_encode_int(encoder, pcm, &bits) <= 0) {
            result = __LINE__;
            break;
        }
        int bytes = speex_bits_write(&bits, packet, sizeof(packet));
        if (bytes <= 0) {
            result = __LINE__;
            break;
        }
        speex_bits_read_from(&bits, packet, bytes);
        if (speex_decode_int(decoder, &bits, decoded) != 0 ||
            (i >= 3 && !has_tone(decoded, frame, rate))) {
            result = __LINE__;
            break;
        }
    }
done:
    speex_bits_destroy(&bits);
    speex_decoder_destroy(decoder);
    speex_encoder_destroy(encoder);
    return result;
}

int test_speex(void)
{
    static const SpeexMode *const modes[] = { &speex_nb_mode, &speex_wb_mode, &speex_uwb_mode };
    for (unsigned i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        int rate = 8000 << i;
        int result = speex_round_trip(modes[i], rate);
        if (result) {
            printf("[codecs] Speex rate=%d\r\n", rate);
            return result;
        }
    }
    return 0;
}

int test_resampler(void)
{
    int result = 0, err;
    int16_t input[480], output[160];
    SpeexResamplerState *state = speex_resampler_init(1, 48000, 16000, 5, &err);
    if (!state) {
        return __LINE__;
    }
    make_tone(input, 480, 48000);
    for (int i = 0; i < 10; ++i) {
        spx_uint32_t in = 480, out = 160;
        if (speex_resampler_process_int(state, 0, input, &in, output, &out) != 0 ||
            in != 480 || out != 160 || (i && !has_tone(output, out, 16000))) {
            result = __LINE__;
            break;
        }
    }
    speex_resampler_destroy(state);
    return result;
}

int test_sonic(void)
{
    int result = 0;
    int16_t pcm[320];
    sonicStream stream = sonicCreateStream(16000, 1);
    if (!stream) {
        return __LINE__;
    }
    sonicSetSpeed(stream, 2.0f);
    make_tone(pcm, 320, 16000);
    for (int i = 0; i < 10; ++i) {
        if (!sonicWriteShortToStream(stream, pcm, 320)) {
            result = __LINE__;
            goto done;
        }
    }
    if (!sonicFlushStream(stream) || abs(sonicSamplesAvailable(stream) - 1600) > 80 ||
        sonicReadShortFromStream(stream, pcm, 320) != 320 || !has_tone(pcm, 320, 16000)) {
        result = __LINE__;
    }
done:
    sonicDestroyStream(stream);
    return result;
}

int test_fvad(void)
{
    int16_t pcm[160] = { 0 };
    Fvad *vad = fvad_new();
    if (!vad) {
        return __LINE__;
    }
    int result = 0;
    if (fvad_set_sample_rate(vad, 16000) || fvad_set_mode(vad, 0) ||
        fvad_process(vad, pcm, 159) != -1 || fvad_process(vad, pcm, 160) != 0) {
        result = __LINE__;
    } else {
        make_tone(pcm, 160, 16000);
        if (fvad_process(vad, pcm, 160) != 1) {
            result = __LINE__;
        }
    }
    fvad_free(vad);
    return result;
}

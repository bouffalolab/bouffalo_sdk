#include <pvmp4audiodecoder_api.h>
#include <string.h>
#include "vectors/aac_mp3_tone.h"

int test_aac(void)
{
    /* Give the bit reader some zero padding after the last ADTS frame. */
    uint8_t input[] = {
#include "vectors/aac_tone.inc"
        0, 0, 0, 0
    };
    const int length = sizeof(input) - 4;
    int offset = 0;
    int result = 0;
    void *state = calloc(1, PVMP4AudioDecoderGetMemRequirements());
    int16_t *pcm = malloc(2048 * sizeof(*pcm));
    tPVMP4AudioDecoderExternal decoder = {
        .desiredChannels = 1,
        .outputFormat = OUTPUTFORMAT_16PCM_INTERLEAVED,
        .pOutputBuffer = pcm,
    };

    if (!state || !pcm || PVMP4AudioDecoderInitLibrary(&decoder, state) != MP4AUDEC_SUCCESS) {
        result = __LINE__;
        goto done;
    }
    for (int frame = 0; frame < 3; ++frame) {
        memset(pcm, 0, 2048 * sizeof(*pcm));
        decoder.pInputBuffer = input + offset;
        decoder.inputBufferCurrentLength = length - offset;
        decoder.inputBufferMaxLength = sizeof(input) - offset;
        decoder.inputBufferUsedLength = 0;
        if (PVMP4AudioDecodeFrame(&decoder, state) != MP4AUDEC_SUCCESS ||
            decoder.inputBufferUsedLength <= 0 || decoder.inputBufferUsedLength > length - offset ||
            decoder.samplingRate != 32000 || decoder.encodedChannels != 1 ||
            decoder.frameLength != 1024 || decoder.audioObjectType != MP4AUDIO_AAC_LC) {
            result = __LINE__;
            goto done;
        }
        offset += decoder.inputBufferUsedLength;
        /* The first frame includes encoder delay. */
        if (frame && !tone_matches(pcm, decoder.frameLength)) {
            result = __LINE__;
            goto done;
        }
    }
    if (offset != length) {
        result = __LINE__;
    }

done:
    free(pcm);
    free(state);
    return result;
}

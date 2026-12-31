#include <pvmp3dec/pvmp3decoder_api.h>
#include <string.h>
#include "vectors/aac_mp3_tone.h"

int test_mp3(void)
{
    /* Keep the decoder state across frames for the MP3 bit reservoir. */
    uint8_t input[] = {
#include "vectors/mp3_tone.inc"
        0, 0, 0, 0
    };
    const int length = sizeof(input) - 4;
    int offset = 0;
    int result = 0;
    void *state = calloc(1, pvmp3_decoderMemRequirements());
    int16_t *pcm = malloc(2304 * sizeof(*pcm));
    tPVMP3DecoderExternal decoder = { 0 };

    if (!state || !pcm) {
        result = __LINE__;
        goto done;
    }
    pvmp3_InitDecoder(&decoder, state);
    decoder.pOutputBuffer = pcm;
    for (int frame = 0; frame < 3; ++frame) {
        memset(pcm, 0, 2304 * sizeof(*pcm));
        decoder.pInputBuffer = input + offset;
        decoder.inputBufferCurrentLength = length - offset;
        decoder.inputBufferMaxLength = sizeof(input) - offset;
        decoder.inputBufferUsedLength = 0;
        decoder.outputFrameSize = 2304;
        if (pvmp3_framedecoder(&decoder, state) != NO_DECODING_ERROR ||
            decoder.inputBufferUsedLength <= 0 || decoder.inputBufferUsedLength > length - offset ||
            decoder.samplingRate != 32000 || decoder.num_channels != 1 ||
            decoder.outputFrameSize != 1152) {
            result = __LINE__;
            goto done;
        }
        offset += decoder.inputBufferUsedLength;
        /* The first frame includes encoder delay. */
        if (frame && !tone_matches(pcm, decoder.outputFrameSize)) {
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

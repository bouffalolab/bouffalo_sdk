#ifndef AAC_MP3_TONE_H
#define AAC_MP3_TONE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

/* FFmpeg's sine source has a peak of 4095. At 32 kHz the 1 kHz signal
 * crosses zero in the positive direction once every 32 PCM samples. */
static bool tone_matches(const int16_t *pcm, unsigned samples)
{
    unsigned crossings = 0;
    unsigned magnitude = 0;
    unsigned cycles = samples / 32;

    for (unsigned i = 0; i < samples; ++i) {
        magnitude += abs(pcm[i]);
        if (i && pcm[i - 1] <= 0 && pcm[i] > 0) {
            ++crossings;
        }
    }
    return magnitude > samples * 2000 && magnitude < samples * 3000 &&
           crossings >= cycles - 1 && crossings <= cycles + 1;
}

#endif

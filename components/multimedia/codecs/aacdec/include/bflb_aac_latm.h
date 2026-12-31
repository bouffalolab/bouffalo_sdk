/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BFLB_AAC_LATM_H
#define BFLB_AAC_LATM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BFLB_AAC_LATM_MAX_ELEMENT_BYTES 2048U
#define BFLB_AAC_LC_SAMPLES_PER_CHANNEL 1024U

typedef struct bflb_aac_latm bflb_aac_latm_t;

/* Open an AAC-LC decoder for 44.1 kHz mono or stereo A2DP. */
bflb_aac_latm_t *bflb_aac_latm_open(unsigned sample_rate, unsigned channels);

/* Decode one complete AudioMuxElement to interleaved PCM16.
 * Accepts AudioMuxVersion 0 and 1, one program, layer and subframe.
 * pcm_samples counts int16_t entries across all channels.
 * Returns the number of PCM entries, -EAGAIN before a StreamMuxConfig,
 * -EBADMSG for malformed input or -ENOTSUP for an unsupported configuration.
 */
int bflb_aac_latm_decode(bflb_aac_latm_t *decoder, const void *data, size_t size, int16_t *pcm, size_t pcm_samples);

void bflb_aac_latm_close(bflb_aac_latm_t *decoder);

#ifdef __cplusplus
}
#endif

#endif

/**
 * @file audio_codec_jy6316.h
 * @brief JY6316 board-level codec driver: JY6311 playback/AEC reference + JY6166 stereo ADC
 */

#ifndef _BSP_COMMON_AUDIO_CODEC_JY6316_H_
#define _BSP_COMMON_AUDIO_CODEC_JY6316_H_

#include "audio_codec_driver.h"
#include "audio_codec_jy6166.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JY6316_JY6311_I2C_ADDR (0x44)
#define JY6316_JY6166_I2C_ADDR JY6166_I2C_ADDR_0

/* Register tokens select the primary codec (0) or stereo ADC (1). */
#define JY6316_JY6311_REG(reg) (reg)
#define JY6316_JY6166_REG(reg) (0x100 | (reg))

typedef struct {
    uint8_t codec_percent[5];
} audio_codec_jy6316_volume_curve_t;

/* Board overlays may provide a strong definition with static storage.
 * Entries are nondecreasing native percentages in 1..100 at user levels
 * 1, 25, 50, 75 and 100. User level 0 always selects DAC silence.
 * Return NULL to use the native percentage scale. */
const audio_codec_jy6316_volume_curve_t *audio_codec_jy6316_speaker_volume_curve(void);

extern const audio_codec_driver_t audio_codec_jy6316_driver;

#ifdef __cplusplus
}
#endif

#endif

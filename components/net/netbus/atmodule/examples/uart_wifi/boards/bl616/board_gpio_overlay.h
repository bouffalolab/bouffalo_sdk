#ifndef _BOARD_GPIO_OVERLAY_H_
#define _BOARD_GPIO_OVERLAY_H_

void board_uartx_gpio_init(void);
#if defined(CONFIG_ATMODULE_BT_A2DP_SINK)
void board_i2s_codec_gpio_init(void);
void board_audio_pll_config_for_rate(unsigned int samplerate_hz);
#endif

#endif /* _BOARD_GPIO_OVERLAY_H_ */

if(CHIP MATCHES "^(bl616|bl602p|bl616cl|bl618dg)$")
    target_sources(app PRIVATE start_load.c)
    target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(CONFIG_GCC_COMPILE_LTO)
        set_source_files_properties(start_load.c TARGET_DIRECTORY app PROPERTIES COMPILE_FLAGS "-fno-lto")
    endif()
endif()

if(CHIP MATCHES "^(bl616|bl602p|bl616cl|bl618dg)$")
    if(CONFIG_PSRAM_XIP)
        target_sources(app PRIVATE psram_xip_heap_init.c)
    elseif(CONFIG_PSRAM)
        target_sources(app PRIVATE psram_heap_init.c)
    endif()
endif()

if(CONFIG_BSP_CONSOLE_USB_CDC)
    target_sources(app PRIVATE usb_app/usb_console.c)
    sdk_add_include_directories(usb_app)
endif()

if(CONFIG_BSP_ETH_PHY)
    target_sources(app PRIVATE eth_phy/eth_phy.c)
    target_sources(app PRIVATE eth_phy/eth_phy_port.c)
    target_sources(app PRIVATE eth_phy/ephy_general.c)
    target_sources(app PRIVATE eth_phy/ephy_lan8720.c)
    sdk_add_include_directories(eth_phy)

    if (CONFIG_BSP_LWIP_NETIF_EMAC)
        sdk_add_include_directories(eth_phy/lwip_netif_emac)  
        target_sources(app PRIVATE eth_phy/lwip_netif_emac/lwip_netif_emac.c)

        if (CONFIG_BSP_LWIP_EMAC_START)
            sdk_add_include_directories(eth_phy/lwip_emac_start)
            target_sources(app PRIVATE eth_phy/lwip_emac_start/lwip_emac_start.c)
        endif()
    endif()
endif()

# Message Router
if(CONFIG_BSP_MR)
    add_subdirectory(msg_router/device)
endif()

# sdh host/common driver
if(CONFIG_BSP_SDH_SD OR CONFIG_BSP_SDH_SDIO)
    target_sources(app PRIVATE sdh/osal/sdh_osal.c)
    target_sources(app PRIVATE sdh/host/sdh_host.c)
    sdk_add_include_directories(sdh/osal)
    sdk_add_include_directories(sdh/host)

    string(TOLOWER ${CHIP} CHIP_NAME_STR)
    sdk_add_compile_definitions(-D CHIP_GLB_HEADER="${CHIP_NAME_STR}_glb.h")
endif()

# sdh sdcard driver
if(CONFIG_BSP_SDH_SD)
    target_sources(app PRIVATE sdh/sd/sdh_sd.c)
    sdk_add_include_directories(sdh/sd)
endif()

# sdh sdio driver
if(CONFIG_BSP_SDH_SDIO)
    target_sources(app PRIVATE sdh/sdio/sdh_sdio.c)
    sdk_add_include_directories(sdh/sdio)
endif()

# Legacy LCD compatibility; remove in the next major SDK release.
if(CONFIG_BSP_LCD)
    add_subdirectory(lcd)
endif()

# display framework
if(CONFIG_BSP_DISPLAY)
    add_subdirectory(display)
endif()

# touch sensor driver
if(CONFIG_BSP_TOUCH)
    target_sources(app PRIVATE touch/touch.c)
    target_sources(app PRIVATE touch/ft6x36_i2c.c)
    target_sources(app PRIVATE touch/gt911_i2c.c)
    sdk_add_include_directories(touch)
endif()

if(CONFIG_BSP_ADC_KEY)
    target_sources(app PRIVATE adckey/adckey.c)
    sdk_add_include_directories(adckey)
endif()

if(CONFIG_BSP_LED_MATRIX)
    if(NOT "${CHIP}" MATCHES "^(bl602p|bl616cl|bl616|bl618dg)$")
        message(FATAL_ERROR "The LED matrix driver supports BL602P, BL616CL, BL616 and BL618DG")
    endif()
    target_sources(app PRIVATE led_matrix/bflb_led_matrix.c)
    sdk_add_include_directories(led_matrix)
endif()

# image sensor driver
if(CONFIG_BSP_IMAGE_SENSOR)
    target_sources(app PRIVATE image_sensor/image_sensor.c)
    sdk_add_include_directories(image_sensor)
    if(CONFIG_BSP_CSI)
        sdk_add_compile_definitions(-DCONFIG_BSP_CSI)
    endif()
endif()

# audio codec driver
if(CONFIG_BSP_AUDIO_CODEC)
    target_sources(app PRIVATE audio_codec/audio_codec.c)
    target_sources(app PRIVATE audio_codec/audio_codec_ac101s.c)
    target_sources(app PRIVATE audio_codec/audio_codec_acm8852.c)
    target_sources(app PRIVATE audio_codec/audio_codec_es8311.c)
    target_sources(app PRIVATE audio_codec/audio_codec_es8388.c)
    target_sources(app PRIVATE audio_codec/audio_codec_es8389.c)
    target_sources(app PRIVATE audio_codec/audio_codec_jy6166.c)
    if(CONFIG_AUDIO_CODEC_JY6416_ENABLE)
        target_sources(app PRIVATE audio_codec/audio_codec_jy6416.c)
    endif()
    if(CONFIG_AUDIO_CODEC_JY6316_ENABLE)
        target_sources(app PRIVATE audio_codec/audio_codec_jy6316.c)
    endif()
    target_sources(app PRIVATE audio_codec/audio_codec_jy6311.c)
    target_sources(app PRIVATE audio_codec/audio_codec_wm8978.c)
    if(CONFIG_BSP_AUDIO_CODEC_BL_ENABLE)
        target_sources(app PRIVATE audio_codec/audio_codec_bl.c)
    endif()
    sdk_add_include_directories(audio_codec)
endif()

if(CONFIG_BSP_AUDIO_PCM OR CONFIG_BSP_AUDIO_PLAYER)
    target_sources(app PRIVATE
        audio_pcm/audio_pcm_engine.c
        audio_pcm/audio_pcm_playback.c
        audio_pcm/audio_pcm_capture.c
        audio_pcm/audio_pcm_transport.c
        audio_pcm/audio_controls.c)
    sdk_add_include_directories(audio_pcm)
    if(CONFIG_BSP_AUDIO_PCM)
        target_sources(app PRIVATE audio_pcm/audio_pcm.c)
    else()
        target_sources(app PRIVATE audio_player/wave_player.c)
        if(CONFIG_PVMP3DEC)
            target_sources(app PRIVATE audio_player/mp3_player.c)
        endif()
    endif()
    if(CONFIG_BSP_AUDIO_PLAYER)
        sdk_add_include_directories(audio_player)
    endif()
endif()

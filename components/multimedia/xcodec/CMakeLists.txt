sdk_generate_library()

sdk_add_include_directories(include interface device/include)
sdk_add_private_include_directories(platform)

sdk_library_add_sources(
    xcodec_dev.c
    xcodec_dev_if.c
    platform/codec_data.c
    platform/xcodec_data_i2s.c
    platform/xcodec_data_audac.c
    platform/xcodec_data_auadc.c
    platform/xcodec_ctrl_i2c.c
    device/audio_codec/xcodec_audio_codec.c
    device/builtin/xcodec_builtin_codec.c
)

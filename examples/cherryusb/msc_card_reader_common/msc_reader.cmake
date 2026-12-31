set(MSC_READER_DIR ${CMAKE_CURRENT_LIST_DIR})
sdk_add_include_directories(${MSC_READER_DIR})
target_sources(app PRIVATE
    ${MSC_READER_DIR}/app_msc_dynamic_media.c
    ${MSC_READER_DIR}/app_media.c
    ${MSC_READER_DIR}/app_sd_monitor.c
    ${MSC_READER_DIR}/sd_backend.c
)

# Empty slots trigger periodic SD probes. Silence the two SDH sources
# that report these expected failures in reader builds.
set_property(SOURCE
    ${BL_SDK_BASE}/bsp/common/sdh/host/sdh_host.c
    ${BL_SDK_BASE}/bsp/common/sdh/sd/sdh_sd.c
    APPEND PROPERTY COMPILE_DEFINITIONS CONFIG_LOG_DISABLE
)

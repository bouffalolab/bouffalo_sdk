sdk_generate_library()

if("${CHIP}" STREQUAL "bl602")
sdk_library_add_sources(Src/${CHIP}/rfparam_adapter.c)
else()
sdk_library_add_sources(Src/rfparam_adapter.c)
endif()
if(("${CHIP}" STREQUAL "bl616cl" OR "${CHIP}" STREQUAL "bl602p"))
sdk_library_add_sources(Src/rfparam_${CHIP}_flash_otp.c)
endif()
if("${CHIP}" STREQUAL "bl618dg")
sdk_library_add_sources(Src/rfparam_bl618dg_flash_otp.c Src/rfparam_bl618dg_efuse.c)
endif()
sdk_library_add_sources(Src/rfparam_rftlv.c)


sdk_add_include_directories(Inc)

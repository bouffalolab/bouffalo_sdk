# Bouffalo SDK integration. Add this directory after enabling CHERRYFLASH.
get_filename_component(CHERRYFLASH_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

sdk_generate_library(cherryflash)
sdk_add_include_directories(${CHERRYFLASH_ROOT} ${CMAKE_CURRENT_LIST_DIR})
sdk_library_add_sources(chry_spi_port_bflb.c)

if(CONFIG_CHERRYFLASH_NAND)
    sdk_add_include_directories(${CHERRYFLASH_ROOT}/nandflash)
    sdk_library_add_sources(
        ${CHERRYFLASH_ROOT}/nandflash/chry_nandflash.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/nand_chip_param.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/esmt.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/etron.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/foresee.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/fudanmicro.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/gigadevice.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/micron.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/mk.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/puya.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/toshiba.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/umtek.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/unim.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/winbond.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/xincun.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/xtx.c
        ${CHERRYFLASH_ROOT}/nandflash/devices/zbit.c
    )
endif()

if(CONFIG_CHERRYFLASH_NOR)
    sdk_add_include_directories(${CHERRYFLASH_ROOT}/norflash)
    sdk_library_add_sources(${CHERRYFLASH_ROOT}/norflash/chry_norflash.c)
endif()

if(CONFIG_CHERRYFLASH_DHARA)
    sdk_add_include_directories(${CHERRYFLASH_ROOT}/third_party/dhara/include)
    sdk_library_add_sources(
        ${CHERRYFLASH_ROOT}/nandflash/dhara_chry_nandflash.c
        ${CHERRYFLASH_ROOT}/nandflash/dhara_chry_nandflash_blockdev.c
        ${CHERRYFLASH_ROOT}/third_party/dhara/dhara/map.c
        ${CHERRYFLASH_ROOT}/third_party/dhara/dhara/journal.c
        ${CHERRYFLASH_ROOT}/third_party/dhara/dhara/error.c
    )
endif()

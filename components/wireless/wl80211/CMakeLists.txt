cmake_minimum_required(VERSION 3.15)

if(DEFINED CONFIG_PROJECT_SDK_VERSION)
    sdk_generate_library(wl80211_plat)
    sdk_add_private_compile_options(-Wno-unused-function)
    sdk_add_private_compile_options(-Wno-unused-variable)
    sdk_add_private_compile_options(-Wstrict-prototypes)

    # !! MANDATORY REQUIREMENT !!
    sdk_add_private_compile_options(-Werror)
    # !! MANDATORY REQUIREMENT !!

    if(CONFIG_GCOV_DUMP)
        sdk_add_private_compile_options(
            --coverage
            -fprofile-dir=/ram
            -fprofile-info-section
        )
    endif()

    sdk_add_include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
    sdk_add_include_directories(${CMAKE_CURRENT_SOURCE_DIR})
    sdk_add_private_include_directories(${CMAKE_CURRENT_SOURCE_DIR}/macsw)

    if(IS_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/src)
        sdk_add_static_library(${CMAKE_BINARY_DIR}/build_wl80211/src/libwl80211_${CHIP}.a)
    else ()
        if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/lib/libwl80211_${CHIP}.a)
            sdk_add_static_library(lib/libwl80211_${CHIP}.a)
        else()
            message(FATAL_ERROR "what happened?")
        endif()
    endif()

    sdk_library_add_sources(wifi_mgmr.c)
    sdk_library_add_sources(wifi_mgmr_cli.c)
    sdk_library_add_sources(country.c)
    sdk_library_add_sources(wl80211_platform.c)
    sdk_library_add_sources(lwip.c)
    sdk_library_add_sources(supplicant.c)
else()
    message(STATUS "WL80211 Standalone build ${BOARD}")
    if(IS_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/src)
        project(wl80211)
        add_subdirectory(src)
    else()
        # The SDK links the prebuilt library in public checkouts.
        project(wl80211 LANGUAGES NONE)
    endif()
endif()

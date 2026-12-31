# library.mk configures this directory as a separate cross-compile project.
# In the SDK build only XCodec IO is compiled from source.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.15)
    project(multimedia LANGUAGES C CXX)
    set(build_codecs ON)
    if(CONFIG_CMAKE_DEFCONFIG)
        include("${CONFIG_CMAKE_DEFCONFIG}")
    else()
        set(build_all_codecs ON)
    endif()
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    set(CMAKE_C_STANDARD 99)
    set(CMAKE_CXX_STANDARD 11)
    set(CMAKE_CXX_EXTENSIONS OFF)
    add_compile_options(${BFLB_RISCV_ARCH_FLAGS} -Os -ffunction-sections -fdata-sections
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
    if(NOT CONFIG_NO_SHORT_ENUMS)
        add_compile_options(-fshort-enums)
    endif()
else()
    sdk_add_subdirectory_ifdef(CONFIG_XCODEC_IO xcodec)
    if(NOT CONFIG_MULTIMEDIA_LIBS)
        return()
    endif()
endif()

add_subdirectory(codecs)

# The standalone package keeps the SDK layout. Ship XCodec IO as source.
if(build_all_codecs)
    install(FILES CMakeLists.txt Kconfig README.md README_CN.md DESTINATION .)
    install(DIRECTORY xcodec DESTINATION . FILES_MATCHING
        PATTERN "*.c" PATTERN "*.h" PATTERN "CMakeLists.txt" PATTERN "*.md")
endif()

SET(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR RISCV)

if(NOT DEFINED ENV{BL_SDK_BASE})
    message(FATAL_ERROR "please set BL_SDK_BASE in your system environment")
endif()

get_filename_component(BL_SDK_BASE $ENV{BL_SDK_BASE} REALPATH)
if(NOT EXISTS ${BL_SDK_BASE})
    message(FATAL_ERROR "BL_SDK_BASE:${BL_SDK_BASE} does not exist")
endif()

set(build_dir ${CMAKE_CURRENT_BINARY_DIR}/build_out)
set(PROJECT_SOURCE_DIR ${BL_SDK_BASE})
set(PROJECT_BINARY_DIR ${build_dir})
set(EXECUTABLE_OUTPUT_PATH ${build_dir})
set(LIBRARY_OUTPUT_PATH ${PROJECT_BINARY_DIR}/lib)

include(${CMAKE_CURRENT_BINARY_DIR}/generated/autoconfig.cmake)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(sdk_intf_lib INTERFACE)
add_library(app STATIC)
target_link_libraries(app sdk_intf_lib)

if(CONFIG_LOG_DISABLE)
    # Disable printf for non-app targets introduced via add_subdirectory below.
    add_compile_options("-Dprintf(...)=")
    add_compile_options("-Dputs(...)=")
    # Keep printf enabled in app.
    target_compile_options(app PRIVATE "-Uprintf")
    target_compile_options(app PRIVATE "-Uputs")
endif()

include(${BL_SDK_BASE}/cmake/toolchain.cmake)
include(${BL_SDK_BASE}/cmake/extension.cmake)
include(${BL_SDK_BASE}/cmake/compiler_flags.cmake)

# Regenerate the build metadata for every configure run. The make wrapper
# re-runs configure before each build, so incremental builds report the
# current build time without rebuilding the whole project.
include(${BL_SDK_BASE}/cmake/build_info.cmake)
set(BFLB_BUILD_INFO_HEADER "${CMAKE_BINARY_DIR}/generated/bflb_build_info.h")
bflb_generate_build_info("${BFLB_BUILD_INFO_HEADER}")

enable_language(C CXX ASM)

add_subdirectory(${BL_SDK_BASE} ${build_dir})

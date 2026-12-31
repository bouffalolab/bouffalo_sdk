if(MINGW OR CYGWIN OR WIN32)
    set(WHERE_CMD where)
    set(TOOLCHAIN_SUFFIX ".exe")
elseif(UNIX OR APPLE)
    set(WHERE_CMD which)
    set(TOOLCHAIN_SUFFIX "")
endif()

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
  set_property(GLOBAL PROPERTY RULE_LAUNCH_COMPILE "${CCACHE_PROGRAM}")
  message(STATUS "Enable ccache")
endif()

set(CMAKE_SYSTEM_NAME Generic)

# specify cross compilers and tools
SET(CMAKE_C_COMPILER ${CROSS_COMPILE}gcc${TOOLCHAIN_SUFFIX} CACHE INTERNAL "")
SET(CMAKE_CXX_COMPILER ${CROSS_COMPILE}g++${TOOLCHAIN_SUFFIX} CACHE INTERNAL "")
set(CMAKE_ASM_COMPILER ${CROSS_COMPILE}gcc${TOOLCHAIN_SUFFIX} CACHE INTERNAL "")
set(CMAKE_LINKER ${CROSS_COMPILE}ld${TOOLCHAIN_SUFFIX} CACHE INTERNAL "")
set(CMAKE_AR ${CROSS_COMPILE}ar${TOOLCHAIN_SUFFIX} CACHE INTERNAL "")
set(CMAKE_ASM_CREATE_STATIC_LIBRARY "<CMAKE_AR> crD <TARGET> <OBJECTS>")
set(CMAKE_C_CREATE_STATIC_LIBRARY "<CMAKE_AR> crD <TARGET> <OBJECTS>")
set(CMAKE_CXX_CREATE_STATIC_LIBRARY "<CMAKE_AR> crD <TARGET> <OBJECTS>")
set(CMAKE_RANLIB ${CROSS_COMPILE}ranlib${TOOLCHAIN_SUFFIX} CACHE INTERNAL "")
set(CMAKE_OBJCOPY ${CROSS_COMPILE}objcopy CACHE INTERNAL "")
set(CMAKE_OBJDUMP ${CROSS_COMPILE}objdump CACHE INTERNAL "")
set(CMAKE_SIZE ${CROSS_COMPILE}size CACHE INTERNAL "")

# Picolibc is mandatory and is the default C library of the supported
# Bouffalo riscv64-unknown-elf toolchain. Do not probe or fall back to Newlib.
set(BFLB_USE_PICOLIBC ON)
add_compile_definitions(BFLB_USE_PICOLIBC=1
                        __PICOLIBC_ERRNO_FUNCTION=__errno)
message(STATUS "Use Picolibc TLS errno")

# The pinned toolchain's picolibc.h undefines __ASSERT_VERBOSE, which makes
# assert() report only "Assertion Failed" without file/line information.
# Pre-include a wrapper that re-enables the verbose assert implementation.
get_filename_component(BFLB_ASSERT_VERBOSE_HEADER
    "${CMAKE_CURRENT_LIST_DIR}/../components/libc/picolibc/assert_verbose.h" ABSOLUTE)
if(NOT DEFINED CONFIG_ASSERT_VERBOSE)
    # Standalone component builds do not load autoconfig.cmake; keep the
    # Kconfig default (disabled) when the caller did not pass the option.
    set(CONFIG_ASSERT_VERBOSE n)
endif()
if(CONFIG_ASSERT_VERBOSE)
    add_compile_options(-imacros ${BFLB_ASSERT_VERBOSE_HEADER})
    if(TARGET app)
        # The SDK package creates app before including this file.
        target_compile_options(app PRIVATE -imacros ${BFLB_ASSERT_VERBOSE_HEADER})
    endif()
endif()

# The SDK is built with a fixed GCC 14.3 toolchain. Deprecated-API diagnostics
# stay visible without letting CONFIG_STRICT turn them into errors; every other
# diagnostic is a hard error in strict builds.
foreach(language C CXX)
    string(APPEND CMAKE_${language}_FLAGS_INIT
           " -Wno-error=deprecated-declarations")
endforeach()

# Fixed ISA/ABI pairs for the Bouffalo toolchain. No multilib probing: the
# toolchain is built specifically for this SDK.
if("${CHIP}" STREQUAL "bl618dg")
    if("${CPU_ID}" STREQUAL "lp")
        set(BFLB_RISCV_ARCH_FLAGS -march=rv32emc_zicsr_zifencei -mabi=ilp32e)
        set(BFLB_RISCV_ARCH_FLAGS_NOFPU ${BFLB_RISCV_ARCH_FLAGS})
    else()
        set(BFLB_RISCV_ARCH_FLAGS -march=rv32imafdc_zicsr_zifencei -mabi=ilp32d)
        set(BFLB_RISCV_ARCH_FLAGS_NOFPU -march=rv32imac_zicsr_zifencei -mabi=ilp32)
    endif()
else()
    set(BFLB_RISCV_ARCH_FLAGS -march=rv32imafc_zicsr_zifencei -mabi=ilp32f)
    set(BFLB_RISCV_ARCH_FLAGS_NOFPU -march=rv32imac_zicsr_zifencei -mabi=ilp32)
endif()

set(CMAKE_C_COMPILER_WORKS 1)
set(CMAKE_CXX_COMPILER_WORKS 1)

set(CMAKE_FIND_ROOT_PATH ${CROSS_COMPILE}gcc)
# search for programs in the build host directories
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
# for libraries and headers in the target directories
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

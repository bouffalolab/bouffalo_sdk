cmake_minimum_required(VERSION 3.15)

find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})

file(GLOB_RECURSE demo_sources "demos/*.c")
sdk_add_include_directories(.)
target_sources(app PRIVATE port/dual_display.c port/dual_lvgl.c ${demo_sources})

set_property(SOURCE port/dual_display.c APPEND PROPERTY COMPILE_DEFINITIONS
    DISPLAY_1_MODULE=${CONFIG_DUAL_DISPLAY_1_MODULE}
    DISPLAY_2_MODULE=${CONFIG_DUAL_DISPLAY_2_MODULE}
    DUAL_DISPLAY_FORMAT=DISPLAY_FMT_${CONFIG_DUAL_DISPLAY_FORMAT})

sdk_set_main_file(main.c)

project(display_lvgl_v9_dual)

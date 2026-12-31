cmake_minimum_required(VERSION 3.15)

find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})

sdk_add_compile_definitions(-D SHELL_THREAD_PRIO=20)
sdk_add_include_directories(.)
include(${BL_SDK_BASE}/examples/cherryusb/msc_card_reader_common/msc_reader.cmake)
sdk_set_main_file(main.c)

target_sources(app PRIVATE
    app_cli.c
    app_usb_msc.c
)

project(cherryusb_msc_card_reader)

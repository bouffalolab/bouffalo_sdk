# Reuse the DK startup, clocks, memory and linker setup with Dock GPIOs.
sdk_add_include_directories(.)
target_sources(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/board_gpio_overlay.c)

add_subdirectory(${BL_SDK_BASE}/bsp/board/bl616cldk bl616cldk)

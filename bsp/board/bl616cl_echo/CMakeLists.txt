# BL616CL Echo board.
# Reuse bl616cldk startup, memory, RF and linker setup; board-specific
# peripheral muxing is provided by board_gpio_overlay.c.
set(BOARD_BASE_PATH ${BL_SDK_BASE}/bsp/board/bl616cldk)

# The board connects only SDH CMD, CLK and DAT0.
sdk_add_compile_definitions(-DCONFIG_SDH_BUS_WIDTH_1LINE=1)

sdk_add_include_directories(.)
target_sources(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/board_gpio_overlay.c)

add_subdirectory(${BOARD_BASE_PATH} bl616cldk)

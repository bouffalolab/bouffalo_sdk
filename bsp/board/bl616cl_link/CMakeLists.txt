if(NOT CHIP STREQUAL "bl616cl")
    message(FATAL_ERROR "bl616cl_link requires CHIP=bl616cl")
endif()

sdk_add_include_directories(.)
target_sources(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/board_gpio_overlay.c)

# Reuse DK startup, memory, RF and linker setup.
add_subdirectory(${BL_SDK_BASE}/bsp/board/bl616cldk bl616cldk)

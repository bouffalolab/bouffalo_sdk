if(NOT CHIP STREQUAL "bl616cl")
    message(FATAL_ERROR "bl616cl_dual_display requires CHIP=bl616cl")
endif()

if(CONFIG_BSP_DISPLAY)
    sdk_add_include_directories(.)
    target_sources(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/board_gpio_overlay.c)
endif()
add_subdirectory(${BL_SDK_BASE}/bsp/board/bl616cldk bl616cldk)

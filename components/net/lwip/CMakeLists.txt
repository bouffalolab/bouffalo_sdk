if(CONFIG_LWIP_IRAM_OPTIMIZATION)
    sdk_add_link_options("-L${CMAKE_CURRENT_SOURCE_DIR}")
    set_property(TARGET sdk_intf_lib APPEND PROPERTY INTERFACE_LINK_DEPENDS
                 "${CMAKE_CURRENT_SOURCE_DIR}/lwip_hotcode.ld.in")
endif()

add_subdirectory(lwip)
add_subdirectory(lwip_apps)


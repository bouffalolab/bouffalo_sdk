sdk_generate_library()

#sdk_add_compile_definitions(-DCONFIG_AT_FAST_OTA=1)
sdk_add_compile_definitions_ifdef(CONFIG_ATMODULE_MQTT           -DMQTT_USE_CUSTOM_SOCKET_HANDLE=1)
sdk_add_compile_definitions_ifdef(CONFIG_LPAPP                   -DCONFIG_ATMODULE_LP=1)
sdk_add_compile_definitions_ifdef(CONFIG_WIFI4                   -DAT_RECONNECT_STACK=384)
sdk_add_compile_definitions(-DCONFIG_CHIP_CPUNAME="${BOARD}")
sdk_add_compile_definitions_ifdef(CONFIG_BLUETOOTH_APP           -DCONFIG_ATMODULE_BLUETOOTH=1)
sdk_add_compile_definitions_ifdef(CONFIG_BLUETOOTH_APP           -DCONFIG_BLE_HOST_CHECK=1)
sdk_add_compile_definitions_ifdef(CONFIG_BLUETOOTH_APP           -DCONFIG_BT_AES_ENCRYPTION=1)

if(CONFIG_ATMODULE_V2_0)
    add_subdirectory(at_core/v2.0)
else()
    add_subdirectory(at_core/v1.0)
endif()

# transport choice
add_subdirectory(transport)

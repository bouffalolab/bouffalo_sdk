# # PRIV_CONFIG_GEN_BLE is and should only be defined in bouffalo.mk in the 'blecontroller_*' component
# ifeq ($(CONFIG_CHIP_NAME),BL702)
# PRIV_CONFIG_GEN_BLE ?= $(CONFIG_BLECONTROLLER_LIB)
# else ifeq ($(CONFIG_CHIP_NAME),BL602)
# PRIV_CONFIG_GEN_BLE ?= $(CONFIG_BLECONTROLLER_LIB)
# else
# PRIV_CONFIG_GEN_BLE ?= $(CONFIG_BTBLECONTROLLER_LIB)
# endif
if(NOT CONFIG_BT_CONTROLLER_DISABLE)
if("${CHIP}" STREQUAL "bl702")
	sdk_ifndef(PRIV_CONFIG_GEN_BLE ${CONFIG_BLECONTROLLER_LIB})
elseif("${CHIP}" STREQUAL "bl602")
	sdk_ifndef(PRIV_CONFIG_GEN_BLE ${CONFIG_BLECONTROLLER_LIB})
else()
	sdk_ifndef(PRIV_CONFIG_GEN_BLE ${CONFIG_BTBLECONTROLLER_LIB})
endif()

# Whitelist of the controller library variants provided per chip; keep in
# sync with the Kconfig controller preset defaults.
if(PRIV_CONFIG_GEN_BLE)
	if("${CHIP}" STREQUAL "bl602" OR "${CHIP}" STREQUAL "bl702")
		set(_ble_valid_libs "m0s0sp;m0s1;m0s1p;m0s1s;m16s1;m1s1;m2s1;m8s1")
	elseif("${CHIP}" STREQUAL "bl616" OR "${CHIP}" STREQUAL "bl618dg")
		set(_ble_valid_libs "ble1m0s1bredr0;ble1m0s1sbredr0;ble1m0s1sbredr1;ble1m10s1bredr0;ble1m10s1bredr1;ble1m2s1bredr0;ble1m2s1bredr1;ble1m4s1bredr1;blespihci;bleuarthci;mfg;uarthci;wlanif")
	elseif("${CHIP}" STREQUAL "bl702l")
		set(_ble_valid_libs "m0s1p;m0s1rp;m0s1sp;m0s2p;m0s4p;m1s1p;m1s1t10;m2s1p;m4s1p;m8s1p;uarthci;uarthcilp")
	elseif("${CHIP}" STREQUAL "bl616cl")
		set(_ble_valid_libs "m0b1;m0s1;m0s1s;m2s1;m4s1;m10s1;mfg;uarthci;wlanif")
	endif()
	if(_ble_valid_libs AND NOT ";${_ble_valid_libs};" MATCHES ";${PRIV_CONFIG_GEN_BLE};")
		message(FATAL_ERROR
			"Unknown controller library '${PRIV_CONFIG_GEN_BLE}' for chip ${CHIP}. "
			"Valid libraries: ${_ble_valid_libs}")
	endif()
	unset(_ble_valid_libs)
endif()
endif()

# Controller preset defaults are resolved by Kconfig.

# Pass EM_SIZE to linker script
if(DEFINED CONFIG_EM_SIZE)
	sdk_add_link_options("-Wl,--defsym,__LD_CONFIG_EM_SIZE=${CONFIG_EM_SIZE}")
endif()

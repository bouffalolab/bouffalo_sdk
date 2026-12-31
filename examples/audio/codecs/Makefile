SDK_DEMO_PATH ?= $(abspath .)
BL_SDK_BASE ?= $(abspath ../../..)
BUILD_DIR ?= build
export BL_SDK_BASE

# Build and run the same test sources on a development host without the BSP.
ifneq ($(filter test lib,$(MAKECMDGOALS)),)
.PHONY: test lib
test:
	cmake -S . -B "$(BUILD_DIR)/host" -DCODECS_HOST_TEST=ON
	cmake --build "$(BUILD_DIR)/host" --parallel $(JOBS)
	cd "$(BUILD_DIR)/host" && ctest --output-on-failure --verbose

lib:
	$(MAKE) -C "$(BL_SDK_BASE)/components/multimedia/codecs" BUILD_DIR="$(abspath $(BUILD_DIR))/archive" JOBS="$(JOBS)"
else
CHIP ?= bl618dg
BOARD ?= $(CHIP)dk
include $(BL_SDK_BASE)/project.build
endif

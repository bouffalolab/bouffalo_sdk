# Build the complete archive and SDK package without an application defconfig.
BL_SDK_BASE ?= $(abspath ../../..)
CHIP ?= bl618dg
BUILD_DIR ?= build
CMAKE ?= cmake
include $(BL_SDK_BASE)/board.build

CODECS_BUILD := $(abspath $(BUILD_DIR)/build_multimedia)

.PHONY: all
all:
	$(CMAKE) -S .. -B "$(CODECS_BUILD)" \
		-DCMAKE_TOOLCHAIN_FILE="$(abspath $(BL_SDK_BASE)/cmake/toolchain.cmake)" \
		-DCROSS_COMPILE=$(CROSS_COMPILE) -DCHIP=$(CHIP) -DCPU_ID=$(CPU_ID) -DCPU_MODEL=$(CPU_MODEL) \
		-DCONFIG_CMAKE_DEFCONFIG= -DCONFIG_NO_SHORT_ENUMS=$(CONFIG_NO_SHORT_ENUMS)
	$(CMAKE) --build "$(CODECS_BUILD)" --parallel $(JOBS)
	$(CMAKE) --install "$(CODECS_BUILD)" --prefix "$(CODECS_BUILD)/package"

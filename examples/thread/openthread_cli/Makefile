SDK_DEMO_PATH ?= $(abspath .)
BL_SDK_BASE ?= $(abspath  ./../../..)

export BL_SDK_BASE

BOARD ?= ${CHIP}dk

CONFIG_OT_FTD ?= y
CONFIG_OT_MTD ?= n
CONFIG_OT_CLI ?= shell

ifeq ($(CONFIG_OT_SERIAL),UART)
  CONFIG_OT_CLI = uart
endif

ifeq ("$(CONFIG_OT_CLI)", "shell")
  CONFIG_SHELL =y
  CONFIG_SHELL_CMD_SIZE =384
  CONFIG_SHELL_THREAD_STACK_SIZE =1024
endif

include $(BL_SDK_BASE)/project.build

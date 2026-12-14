###############################################################################
#
# Copyright (C) 2026 Analog Devices, Inc.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
##############################################################################

# This file can be used to set build configuration
# variables.  These variables are defined in a file called
# "Makefile" that is located next to this one.

# For instructions on how to use this system, see
# https://analogdevicesinc.github.io/msdk/USERGUIDE/#build-system

# **********************************************************

# Add your config here!

# Enable the RISC-V loader
RISCV_LOAD = 1

# The RISCV application can be changed by specifying it in the line below.
RISCV_APP = ../riscv

# Add library dependencies
include config.mk

# Touch project.mk if config.mk changes, so that we rebuild all sources and libraries
CONFIGMK ?= $(abspath ./config.mk)
$(PROJECTMK): $(CONFIGMK)
	@touch $(PROJECTMK)

# Add compiler flags to enable source navigation in ELF File Explorer
PROJ_CFLAGS += -fdump-rtl-expand
PROJ_CFLAGS += -fdump-rtl-dfinish
PROJ_CFLAGS += -fdump-ipa-cgraph
PROJ_CFLAGS += -fstack-usage
PROJ_CFLAGS += -gdwarf-4

# Use the generated linker file from the project
LINKERFILE = memory.ld

# Hand-written gesture port; keep with the matching memory.ld.
VPATH += ../common
IPATH += ../common
VPATH += gesture
IPATH += gesture
PROJ_LDFLAGS += -lm

BUILD_DIR ?= $(CURDIR)/build
PROJECT ?= m4

STACK_SIZE = 4096

LIB_FREERTOS = 1
CAMERA = OV7692
MXC_OPTIMIZE_CFLAGS = -O2

UART_BAUD ?= 921600
PROJ_CFLAGS += -DAPP_UART_BAUD=$(UART_BAUD)
HID_BAUD ?= 2500000
PROJ_CFLAGS += -DVW_BAUD=$(HID_BAUD)

# VoiceHID v33 Chinese direction model and RTOS microphone adapter.
VPATH += voice
IPATH += voice
PROJ_CFLAGS += -ffp-contract=off -DVOICE_HOP_SAMPLES=160u
IPATH += src

# Host defaults shared by the top-level build and the IDO submakes.
SHELL := /bin/bash
HOST_OS := $(shell uname -s)
ifeq ($(HOST_OS),Linux)
N64_INST ?= $(HOME)/.local/n64_inst
GMAKE ?= make
GM4 ?= m4
CRYPT_LIBS ?= -lcrypt
else
N64_INST ?= $(HOME)/Library/n64-toolchain
GMAKE ?= gmake
GM4 ?= gm4
endif
export N64_INST

IDO_HEADERS ?= 65
ifneq ($(IDO_HEADERS),65)
$(error Only the IRIX 6.5 headers are supported)
endif

LIBDRAGON ?= $(HOME)/Work/N64/libdragon
FONT := $(or $(wildcard $(N64_INST)/mips64-elf/include/font.h),$(LIBDRAGON)/include/font.h)

# Selected sources from pdaxrom/rebsd da32076fc31838d18539367d14789c21c56307f6.
# Keep the originals here and apply the IRIX patches only under out/.
IP64_SYS_SRC := n64/vendor/rebsd/sys
IP64_CMD_SRC := n64/vendor/rebsd/src/cmd

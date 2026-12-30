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
LIBDRAGON ?= $(HOME)/Work/N64/libdragon
FONT := $(or $(wildcard $(N64_INST)/mips64-elf/include/font.h),$(LIBDRAGON)/include/font.h)

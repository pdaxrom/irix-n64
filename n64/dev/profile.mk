# All guest tools and images use the 6.5 o32 runtime.
COMPILER ?= ido71
ifneq ($(COMPILER),ido71)
$(error The IRIX 6.5 SDK requires COMPILER=ido71)
endif
ifneq ($(filter-out 0,$(MIPSPRO_LMUTIL)),)
$(error MIPSPRO_LMUTIL is unavailable with IDO 7.1)
endif
DEV_PRODUCT := 7\.1
SYSTEM65_DIR := out/dev/system-irix65
# Resolve the directory in the context of the requested image.
SDK_DIR = $(if $(filter 1,$(FULL_USB)),out/dev/usb-irix65,out/dev/sdk20l-irix65)
SDK_ROOTFS_KB ?= 49152

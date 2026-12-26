# Guest C toolchain. The host kernel build is independent of this choice.
COMPILER ?= ido71
ifeq ($(COMPILER),ido71)
SDK_DIR := out/dev/sdk20l
DEV_PRODUCT := 7\.1
else ifeq ($(COMPILER),mipspro73)
SDK_DIR := out/dev/sdk20l-mipspro73
DEV_PRODUCT := 6\.2
else
$(error Expected COMPILER=ido71 or COMPILER=mipspro73)
endif
DEV_DIR := out/dev/$(COMPILER)

# Keep the source-built system and its test credentials out of the 6.2 tree.
ifeq ($(IRIX65),1)
ifneq ($(COMPILER),ido71)
$(error IRIX65=1 requires COMPILER=ido71)
endif
SDK_DIR := out/dev/sdk20l-irix65
ifeq ($(FULL_USB),1)
SDK_DIR := out/dev/usb-irix65
endif
SYSTEM65_DIR := out/dev/system-irix65
SDK_ROOTFS_KB ?= 49152
endif

MIPSPRO_LMUTIL ?= 0
ifeq ($(MIPSPRO_LMUTIL),1)
ifneq ($(COMPILER),mipspro73)
$(error MIPSPRO_LMUTIL=1 requires COMPILER=mipspro73)
endif
else ifneq ($(MIPSPRO_LMUTIL),0)
$(error Expected MIPSPRO_LMUTIL=0 or MIPSPRO_LMUTIL=1)
endif

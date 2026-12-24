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

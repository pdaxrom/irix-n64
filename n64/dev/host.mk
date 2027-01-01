# Run at the repository root, after building mkfs_efs.
.DEFAULT_GOAL := image
.DELETE_ON_ERROR:
D := out/dev
include n64/host.mk
include n64/dev/profile.mk
include n64/efs/power.mk
MEDIA := $(D)/media
DEV_MEDIA := $(MEDIA)/$(COMPILER)
INST_ROOT ?= /Volumes/Distr/IRIX/inst
# Only compiler media are needed. No installed IRIX system is imported.
IDO71_DIST ?= $(INST_ROOT)/IRIX/irix62/devopts-7.1/dist
CXX_DEV_DIST ?= $(INST_ROOT)/IRIX/irix62/devf
DISK ?= irix
MKFS_EFS ?= out/macos-efs/mkfs_efs
EPOCH := $(if $(SOURCE_DATE_EPOCH),$(SOURCE_DATE_EPOCH),946684800)
INIT_FILES := $(if $(MULTI_PROTO),$(MULTI_INIT),$(POWER_INIT))
DEV_FILES := $(addprefix $(DEV_MEDIA)/,c_dev.idb c_dev.sw compiler_dev.idb compiler_dev.sw \
    compiler_eoe.idb compiler_eoe.sw compiler_eoe.hdr c_eoe.idb c_eoe.sw)
TOOLS := cat chmod date dd echo expr grep init ln ls make mkdir pwd rm sed sh sleep stty sulogin sync test uadmin uname wc swap
OBJTOOLS := ar nm size strip
PASS := as0 as1 driver ugen ujoin uld umerge uopt usplit $(OBJTOOLS)
CC_HDR := alloca float inttypes math stdarg svr4_math values varargs
MIPSPRO73 ?= $(INST_ROOT)/IRIX/irix65x/mipspro-7.3/dist

ifeq ($(WITH_N64),1)
DEV_FILES += $(DEV_MEDIA)/dev
INIT_FILES := n64/sdk/inittab $(INIT_FILES)
IMAGE := $(SDK_DIR)
OS := $(INST_ROOT)/n64/OS2.0L/dist
OS_FILES := $(MEDIA)/os/ultra.idb $(MEDIA)/os/ultra.dev
ifeq ($(FULL_USB),1)
OS_FILES += $(MEDIA)/os/ultra
DEV_FILES += $(addprefix $(DEV_MEDIA)/,c++_eoe.idb c++_eoe.sw)
DEV_FILES += $(addprefix $(DEV_MEDIA)/,c_dev c_dev.man compiler_dev compiler_dev.man compiler_eoe compiler_eoe.man)
endif
IPL3_COMPAT ?= $(LIBDRAGON)/boot/bin/ipl3_compat.z64
PR := Boot pif2Boot font romheader nld rspboot.o gspF3DEX2.fifo.o gspF3DEX2.xbus.o
TRI := onetri.c dram_stack.c rdp_output.c static.c cfb.c rsp_cfb.c brick.h onetri.h spec Makefile
$(OS_FILES): $(MEDIA)/os/%: $(OS)/%
image: $(OS_FILES) $(IPL3_COMPAT) $(D)/product
define install_sdk
mkdir -p usr/include/PR usr/lib/PR usr/lib/inst usr/src/PR/demos/onetri; \
"$(abspath $(D))/product" dev sw lib "$(EPOCH)" < "$(abspath $(DEV_MEDIA))/dev" > usr/lib/inst/dev; \
echo '# EFS with a RAM-backed /var' > etc/fstab; \
headers=$$(grep '^f ' "$(abspath $(MEDIA))/os/ultra.idb" | cut -d' ' -f5 | grep '^usr/include/PR/[A-Za-z0-9_.-]*\.h$$'); \
load os/ultra dev usr/include/ultra64.h $$headers usr/sbin/makerom usr/sbin/r4300_check \
    usr/lib/libultra_rom.a $(addprefix usr/lib/PR/,$(PR)) $(addprefix usr/src/PR/demos/onetri/,$(TRI)); \
test "$$(wc -c < "$(abspath $(IPL3_COMPAT))")" -eq 4096; \
cp "$(abspath $(IPL3_COMPAT))" sdk/ipl3_compat.z64; \
cp "$(CURDIR)"/n64/sdk/spec "$(CURDIR)"/n64/sdk/video.c "$(CURDIR)"/n64/sdk/build sdk/; \
cp "$(CURDIR)"/n64/sdk/Makefile sdk/N64.mk;
endef
ifeq ($(ZRAM_TEST),1)
IMAGE := $(D)/zram
install_test = cp "$(CURDIR)/n64/tests/zram" sdk/build; cp "$(CURDIR)/n64/tests/zram.c" sdk/;
else ifneq ($(RSS_TEST),)
ifneq ($(RSS_TEST),expand)
ifneq ($(RSS_TEST),deroff)
$(error Expected CC_SAMPLE=deroff or CC_SAMPLE=expand)
endif
endif
IMAGE := $(D)/rss/$(RSS_TEST)/$(COMPILER)
install_test = cp "$(CURDIR)/n64/tests/cc-rss" sdk/build; cp "$(CURDIR)/orig/eoe/cmd/$(RSS_TEST)/$(RSS_TEST).c" sdk/;
else ifeq ($(CART_TEST),1)
IMAGE := $(D)/romfs-test
install_test = cp "$(CURDIR)/n64/tests/cart-test" sdk/;
endif
endif

$(DEV_FILES): $(DEV_MEDIA)/%: $(IDO71_DIST)/%
$(DEV_FILES) $(OS_FILES):
	@mkdir -p $(@D)
	@set -eu; umask 077; tmp="$@.$$$$"; trap 'rm -f "$$tmp"' EXIT; \
	    cp "$<" "$$tmp"; mv "$$tmp" "$@"

$(D)/inst $(D)/product: $(D)/%: n64/dev/%.c
	mkdir -p $(@D)
	@set -eu; tmp="$@.$$$$"; trap 'rm -f "$$tmp"' EXIT; \
	    $(CC) -Wall -Wextra -std=gnu11 -O2 $< -o "$$tmp"; mv "$$tmp" "$@"
$(D)/product: n64/dev/product.h

include n64/efs/commands.mk

ifeq ($(WITH_N64),1)
# EFS uses 512-byte blocks.
# The 128 MiB ares cartridge reserves 136 KiB for firmware and ROMFS
# metadata plus one 4 KiB sector to exercise a fragmented root image.
SDK_MIN_KB := 40960
export SDK_ROOTFS_KB
SDK_INODES := 1024
GEOMETRY := $$((SDK_ROOTFS_KB * 2)) $(SDK_INODES) 1 32 511 1 1
ifeq ($(FULL_USB),1)
GEOMETRY := 2097152 32768 1 32 30832 1 1
else
.PHONY: check-sdk-size
image: check-sdk-size
check-sdk-size:
	@case "$$SDK_ROOTFS_KB" in ''|0*|*[!0-9]*) \
	    echo 'SDK_ROOTFS_KB must be a positive decimal integer in KiB' >&2; exit 1;; esac; \
	if ! test "$$SDK_ROOTFS_KB" -ge $(SDK_MIN_KB) || ! test "$$SDK_ROOTFS_KB" -le 130932 || \
	    test $$((SDK_ROOTFS_KB % 4)) -ne 0; then \
	    echo 'SDK_ROOTFS_KB must be a multiple of 4 from $(SDK_MIN_KB) to 130932 KiB' >&2; exit 1; \
	fi
endif
endif
define stage_multi
$(stage_commands) \
cp $(MULTI_FILES) "$$tmp/"; \
cp $(KERNEL) "$$tmp/unix"; \
(cd "$$tmp/root"; cp sbin/init sbin/sleep sbin/sync sbin/uadmin etc/TIMEZONE ..); \
cp $(POWER_SCRIPTS) "$$tmp/"; \
cat $(INIT_FILES) >> "$$tmp/inittab";
endef

include n64/dev/irix65/stage.mk
ifeq ($(FULL_USB),1)
include n64/dev/usb.mk
endif

ifneq ($(SYSTEM_ONLY),1)
image: $(D)/inst $(DEV_FILES)
define install_compiler
load $(COMPILER)/c_eoe sw usr/lib/libexc.so; \
load $(COMPILER)/compiler_eoe sw lib/cpp usr/sbin/mipscheck usr/include/sgidefs.h; \
load $(COMPILER)/compiler_eoe hdr $(addprefix usr/include/,$(addsuffix .h,$(CC_HDR))); \
load $(COMPILER)/c_dev sw usr/lib/acpp usr/lib/err.english.cc; \
load $(COMPILER)/c_dev sw usr/lib/cfe usr/lib/copt; \
load $(COMPILER)/compiler_dev sw $(addprefix usr/lib/,$(PASS)); \
$(install_drivers) \
for tool in cc as; do ln -s driver usr/lib/$$tool; done; \
ln -s ../../lib/cpp usr/lib/cpp; \
ln -s uld usr/lib/old_ld; ln -s crt1.o usr/lib/acrt1.o; ln -s mipscheck usr/sbin/u64check; \
cp "$(CURDIR)"/n64/dev/build sdk/irix; \
cp "$(CURDIR)"/n64/dev/Makefile "$(CURDIR)"/n64/dev/hello.c \
    "$(CURDIR)"/orig/eoe/cmd/echo/echo.c sdk/; \
$(install_sdk) \
$(install_test)
endef
endif

# Populate a fresh tree to catch duplicate names and avoid stale files.
.PHONY: image
image: $(POWER_STAGE) $(INIT_FILES)
	@set -eu; umask 077; mkdir -p $(IMAGE); \
	tmp=$$(mktemp -d $(IMAGE)/build.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	mkdir "$$tmp/root"; \
	(cd "$$tmp/root"; \
	    mkdir -p dev hw romfs etc $(LIBDIRS) sbin var usr/bin usr/bsd usr/etc usr/sbin $(addprefix usr/,$(LIBDIRS)) $(if $(SYSTEM_ONLY),,sdk usr/include/sys); \
	    load() { pkg="$(abspath $(MEDIA))/$$1"; part=$$2; shift 2; "$(abspath $(D))/inst" "$$pkg.idb" "$$pkg.$$part" "$$@"; }; \
	    $(install_base) \
	    ln -s sbin bin; ln -s var tmp; ln -s ../sbin/init etc/init; \
	    for dev in console null zero tty hdsp; do ln -s ../hw/$$dev dev/$$dev; done; \
	    for dev in syscon systty; do ln -s console dev/$$dev; done; \
	    for tool in cp mv; do ln -s ln sbin/$$tool; done; \
	    for tool in $(TOOLS) cp mv; do ln -s ../../sbin/$$tool usr/bin/$$tool; done; \
	    $(if $(MULTI_PROTO),for tool in df du hinv lsusb top ps kill killall awk chgrp vi view $(CMD_BIN) $(filter-out $(TOOLS),$(CMD_SBIN)); do \
	            ln -s ../../sbin/$$tool usr/bin/$$tool; done; \
	        for tool in df top gzip gunzip; do ln -s ../../sbin/$$tool usr/sbin/$$tool; done; \
	        for lib in $(CMD_LIB); do ln -s ../../lib/$$lib usr/lib/$$lib; done;) \
	    for lib in $(LIBDIRS); do ln -s ../../$$lib/libc.so.1 usr/$$lib/libc.so.1; ln -s libc.so.1 usr/$$lib/libc.so; done; \
	    ln -s ../../lib/libmalloc.so usr/lib/libmalloc.so; \
	    echo 'is:s:initdefault:' > etc/inittab; echo TZ=UTC0 > etc/TIMEZONE; \
	    cat $(abspath $(INIT_FILES)) >> etc/inittab; \
	    cp $(abspath $(POWER_SCRIPTS)) etc/; ln -s ../sbin/uadmin etc/uadmin; \
	    for p in $(POWER_CMDS); do ln -s ../etc/$$p sbin/$$p; ln -s ../../etc/$$p usr/bin/$$p; done; \
	    $(install_compiler) \
	    $(install_usb) \
	); \
	$(stage_multi) \
	set -- $(GEOMETRY); \
	sh n64/dev/proto "$$tmp/root" "$$1" "$$2" $(abspath $(MULTI_PROTO)) > "$$tmp/root.proto"; \
	(cd "$$tmp"; SOURCE_DATE_EPOCH=$(EPOCH) $(abspath $(MKFS_EFS)) -q -R root image "$$@" root.proto); \
	mv "$$tmp/root.proto" $(IMAGE)/$(if $(filter test,$(DISK)),test,root).proto; \
	mv "$$tmp/image" $(IMAGE)/$(DISK).efs

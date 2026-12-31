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
IRIX62 := $(INST_ROOT)/IRIX/irix62
BASE := $(IRIX62)/1/dist
IMAGE := $(DEV_DIR)
DISK ?= irix
MKFS_EFS ?= out/macos-efs/mkfs_efs
EPOCH := $(if $(SOURCE_DATE_EPOCH),$(SOURCE_DATE_EPOCH),946684800)
GEOMETRY := 40960 512 1 32 511 1 1
INIT_FILES := $(if $(MULTI_PROTO),$(MULTI_INIT),$(POWER_INIT))
BASE_FILES := $(addprefix $(MEDIA)/base/eoe.,idb sw hdr)
DEV_FILES := $(addprefix $(DEV_MEDIA)/,c_dev.idb c_dev.sw compiler_dev.idb compiler_dev.sw \
    dev.idb dev.sw compiler_eoe.idb compiler_eoe.sw compiler_eoe.sw32)
TOOLS := cat chmod date dd echo expr grep init ln ls make mkdir pwd rm sed sh sleep stty sulogin sync test uadmin uname wc
INC := asm assert ctype dirent errno fcntl getopt grp limits locale memory paths pwd re_comp regdef \
    siginfo signal stddef stdio stdlib strings time ucontext unistd utime wait
SYS := asm bsd_types dirent errno fcntl fpregdef mman param procset regdef resource select siginfo signal \
    stat syscall sysinfo systeminfo sysmacros sysmp time times types ucontext uio unistd utime wait
LIBDIRS := lib lib32
OBJTOOLS := ar nm size strip
PASS := as0 as1 driver driverwrap ld ugen ujoin uld umerge uopt usplit $(OBJTOOLS)
define install_drivers
for tool in cc ld as $(OBJTOOLS); do ln -s ../lib/driverwrap usr/bin/$$tool; done;
endef
CC_HDR := alloca float inttypes math stdarg svr4_math values varargs
# The 7.3 disc carries a separate C front end for IRIX 6.2 in dist/.
MIPSPRO73 ?= $(INST_ROOT)/IRIX/irix65x/mipspro-7.3/dist
ifeq ($(COMPILER),mipspro73)
DEV_FILES += $(addprefix $(DEV_MEDIA)/,compiler_dev.hdr c_fe.idb c_fe.sw)
TOOLS += sysinfo
install_sysinfo = ln -s ../sbin/sysinfo etc/sysinfo;
ifeq ($(MIPSPRO_LMUTIL),1)
# IRIX 6.2 Development Foundation, license_eoe.sw.flexlm_utils.
DEV_FILES += $(addprefix $(DEV_MEDIA)/,license_eoe.idb license_eoe.sw)
LM_LINKS := lmcksum lmdiag lmdown lmhostid lmremove lmreread lmstat lmver
define install_lmutil
load $(COMPILER)/license_eoe sw usr/sbin/lmutil; \
for tool in $(LM_LINKS); do ln -s lmutil usr/sbin/$$tool; done;
endef
endif
HDR_PKG := compiler_dev
EXC_PKG := compiler_eoe
FE_PKG := c_fe
else
DEV_FILES += $(addprefix $(DEV_MEDIA)/,compiler_eoe.hdr c_eoe.idb c_eoe.sw)
HDR_PKG := compiler_eoe
EXC_PKG := c_eoe
FE_PKG := c_dev
endif
ifeq ($(CART_TEST),1)
IMAGE := $(D)/romfs-test
install_test = load base/eoe sw usr/bin/cmp usr/bin/rmdir usr/lib/libw.so; cp "$(CURDIR)"/n64/tests/cart-test sdk/;
else
TOOLS += swap
endif

ifeq ($(WITH_N64),1)
ifneq ($(IRIX65),1)
BASE_FILES += $(addprefix $(MEDIA)/base/c++_eoe.,idb sw)
SDK_BASE := usr/sbin/showprods usr/lib/libinst.so
define install_sdk_runtime
load base/c++_eoe sw usr/lib/libC.so.1; \
ln -s libC.so.1 usr/lib/libC.so;
endef
endif
DEV_FILES += $(DEV_MEDIA)/dev
INIT_FILES := n64/sdk/inittab $(INIT_FILES)
IMAGE := $(SDK_DIR)
GEOMETRY := 49152 512 1 32 511 1 1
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
$(install_sdk_runtime) \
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
else ifeq ($(ZRAM_TEST),1)
IMAGE := $(D)/zram
install_sdk = cp "$(CURDIR)/n64/tests/zram" sdk/build; cp "$(CURDIR)/n64/tests/zram.c" sdk/;
else ifneq ($(RSS_TEST),)
ifneq ($(RSS_TEST),expand)
ifneq ($(RSS_TEST),deroff)
$(error Expected CC_SAMPLE=deroff or CC_SAMPLE=expand)
endif
endif
IMAGE := $(D)/rss/$(RSS_TEST)/$(COMPILER)
install_sdk = cp "$(CURDIR)/n64/tests/cc-rss" sdk/build; cp "$(CURDIR)/orig/eoe/cmd/$(RSS_TEST)/$(RSS_TEST).c" sdk/;
else
install_sdk = ln -s irix sdk/build;
endif

$(BASE_FILES): $(MEDIA)/base/%: $(BASE)/%
ifeq ($(COMPILER),mipspro73)
DEVF_FILES := $(filter $(DEV_MEDIA)/compiler_% $(DEV_MEDIA)/c_dev.% $(DEV_MEDIA)/license_eoe.%,$(DEV_FILES))
$(DEVF_FILES): $(DEV_MEDIA)/%: $(IRIX62)/devf/%
$(filter $(DEV_MEDIA)/dev%,$(DEV_FILES)): $(DEV_MEDIA)/%: $(IRIX62)/devlibs/%
$(filter $(DEV_MEDIA)/c_fe.%,$(DEV_FILES)): $(DEV_MEDIA)/%: $(MIPSPRO73)/%
else
$(DEV_FILES): $(DEV_MEDIA)/%: $(IRIX62)/devopts-7.1/dist/%
endif
$(BASE_FILES) $(DEV_FILES) $(OS_FILES):
	@mkdir -p $(@D)
	@set -eu; umask 077; tmp="$@.$$$$"; trap 'rm -f "$$tmp"' EXIT; \
	    cp "$<" "$$tmp"; mv "$$tmp" "$@"

$(D)/inst $(D)/product: $(D)/%: n64/dev/%.c
	mkdir -p $(@D)
	@set -eu; tmp="$@.$$$$"; trap 'rm -f "$$tmp"' EXIT; \
	    $(CC) -Wall -Wextra -std=gnu11 -O2 $< -o "$$tmp"; mv "$$tmp" "$@"
$(D)/product: n64/dev/product.h

include n64/efs/commands.mk

ifneq ($(MULTI_PROTO),)
# Keep the installer tree independent of irix-root. The shared prototype
# takes absolute paths from that tree and relative paths from the staging area.
ifeq ($(WITH_N64),1)
# EFS uses 512-byte blocks.
# The 128 MiB ares cartridge reserves 136 KiB for firmware and ROMFS
# metadata plus one 4 KiB sector to exercise a fragmented root image.
SDK_INODES := 640
ifeq ($(IRIX65),1)
SDK_MIN_KB := 40960
export SDK_ROOTFS_KB
SDK_INODES := 1024
else ifeq ($(MIPSPRO_LMUTIL),1)
# lmutil and sysinfo need one more 511-sector group. Leave some working
# space by default while allowing a smaller read-only root.
SDK_MIN_KB := 33024
export SDK_ROOTFS_KB ?= 33792
else
SDK_MIN_KB := 32768
export SDK_ROOTFS_KB ?= $(SDK_MIN_KB)
endif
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
else
GEOMETRY := 55296 768 1 32 511 1 1
endif
# Share libc with the installer tools to leave room for the kernel-matched netstat.
SHARED_TOOLS := usr/bsd/logger usr/bsd/hostname usr/etc/route
MULTI_BASE := etc/protocols usr/etc/ifconfig usr/etc/ping $(SHARED_TOOLS)
define stage_multi
$(stage_commands) \
cp $(filter-out $(addprefix %/,$(notdir $(SHARED_TOOLS) $(REPLACED_TOOLS))),$(MULTI_FILES)) "$$tmp/"; \
cp $(KERNEL) "$$tmp/unix"; \
(cd "$$tmp/root"; cp sbin/init sbin/sleep sbin/sync sbin/uadmin $(SHARED_TOOLS) etc/TIMEZONE ..); \
cp $(POWER_SCRIPTS) "$$tmp/"; \
cat $(INIT_FILES) >> "$$tmp/inittab";
endef
endif

# Supply unmodified o32 tools when the saved Indy tree predates them.
.PHONY: power-tools eoe-files
eoe-files: $(D)/inst $(MEDIA)/base/eoe.idb $(MEDIA)/base/eoe.sw
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(D)/tools.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	(cd "$$tmp"; mkdir -p $(sort $(dir $(EOE_FILES))); \
	    "$(abspath $(D))/inst" "$(abspath $(MEDIA))/base/eoe.idb" \
	        "$(abspath $(MEDIA))/base/eoe.sw" $(EOE_FILES)); \
	mkdir -p $(D)/tools; cp -R "$$tmp"/. $(D)/tools/

power-tools: $(D)/inst $(MEDIA)/base/eoe.idb $(MEDIA)/base/eoe.sw
	@set -eu; umask 077; mkdir -p $(POWER_DIR)/bin; \
	tmp=$$(mktemp -d $(POWER_DIR)/tools.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	mkdir "$$tmp/sbin"; \
	(cd "$$tmp"; "$(abspath $(D))/inst" "$(abspath $(MEDIA))/base/eoe.idb" \
	    "$(abspath $(MEDIA))/base/eoe.sw" sbin/sync sbin/sleep sbin/uadmin); \
	mv "$$tmp"/sbin/* $(POWER_DIR)/bin/

ifeq ($(IRIX65),1)
include n64/dev/irix65/stage.mk
ifeq ($(FULL_USB),1)
include n64/dev/usb.mk
endif
else
define install_base
load base/eoe sw etc/ioctl.syscon $(MULTI_BASE) $(SDK_BASE) $(addprefix sbin/,$(TOOLS)) \
    lib/libc.so.1 lib/libmalloc.so lib32/libc.so.1 $(if $(MULTI_PROTO),,usr/lib/libgen.so) usr/lib32/libgen.so \
    usr/lib32/libmalloc.so usr/include/standards.h usr/include/string.h \
    $(addprefix usr/include/sys/,$(addsuffix .h,$(SYS))); \
load base/eoe hdr $(addprefix usr/include/,$(addsuffix .h,$(INC))); \
load $(COMPILER)/compiler_eoe sw lib/rld usr/lib/libm.so; \
load $(COMPILER)/compiler_eoe sw32 lib32/rld; \
load $(COMPILER)/dev sw usr/lib/crt1.o usr/lib/crtn.o;
endef
endif

# The standalone 6.5 system has no dependency on any installer media.
ifneq ($(SYSTEM_ONLY),1)
image: $(D)/inst $(BASE_FILES) $(DEV_FILES)
define install_compiler
load $(COMPILER)/$(EXC_PKG) sw usr/lib/libexc.so; \
load $(COMPILER)/compiler_eoe sw lib/cpp usr/sbin/mipscheck usr/include/sgidefs.h; \
load $(COMPILER)/$(HDR_PKG) hdr $(addprefix usr/include/,$(addsuffix .h,$(CC_HDR))); \
load $(COMPILER)/c_dev sw usr/lib/acpp usr/lib/err.english.cc; \
load $(COMPILER)/$(FE_PKG) sw usr/lib/cfe usr/lib/copt; \
load $(COMPILER)/compiler_dev sw $(addprefix usr/lib/,$(PASS)); \
$(install_sysinfo) \
$(install_lmutil) \
$(install_drivers) \
for tool in cc as; do ln -s driver usr/lib/$$tool; done; \
ln -s ../../lib/cpp usr/lib/cpp; \
ln -s uld usr/lib/old_ld; ln -s crt1.o usr/lib/acrt1.o; ln -s mipscheck usr/sbin/u64check; \
cp "$(CURDIR)"/n64/dev/build sdk/irix; \
cp "$(CURDIR)"/n64/dev/Makefile "$(CURDIR)"/n64/dev/hello.c \
    "$(CURDIR)"/orig/eoe/cmd/echo/echo.c sdk/; \
$(install_test) \
$(install_sdk)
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

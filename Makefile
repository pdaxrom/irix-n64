# Workstation front end. Native kernel tools run only in the private Indy tree.
include n64/host.mk
INDY ?=
CART_POLL ?= 0
CART_USB ?= $(if $(filter 1,$(CART_POLL)),0,1)
VAR_KB ?= 128
ZRAM_LIMIT_KB ?= 384
ifdef VAR_COMPRESS
ifneq ($(VAR_COMPRESS),0)
ifneq ($(VAR_COMPRESS),1)
$(error VAR_COMPRESS must be 0 or 1)
endif
endif
endif
ifneq ($(CART_POLL),0)
ifneq ($(CART_POLL),1)
$(error CART_POLL must be 0 or 1)
endif
endif
ifneq ($(CART_USB),0)
ifneq ($(CART_USB),1)
$(error CART_USB must be 0 or 1)
endif
ifeq ($(CART_POLL),1)
$(error CART_POLL=1 requires CART_USB=0 because USB shares the CART interrupt)
endif
endif
SSH ?= ssh
OUT = out
TREE = irix657m-o32
REMOTE = $(TREE)/ip64/irix/kern/IP64O32bootarea
INPUTS = irix/kern irix/include irix/cmd/lboot eoe/include
SHARED = compat.patch chunk-color.patch lboot.patch sync_o32.s
NATIVE_HELPERS = compile host-tools patch-tree plan setup
IP20_HELPERS = build env link relink targets
NATIVE_MASTER = $(OUT)/native/master.ip64.c
N64_SRC = $(IP64_SYS_SRC)/mips/n64
USB_SRC = $(N64_SRC)/n64cart_usbnet.c
USBH_STAGE = $(OUT)/usbh/.stage
INPUT_SRC = $(addprefix $(N64_SRC)/,si.c si.h joybus.c joybus.h)
INPUT_STAGE = $(OUT)/input/.stage
PROCLAIM_SRC = out/proclaim-src
RAMCOMP_STAGE = $(OUT)/ramcomp/.stage
RAMCOMP_INPUT = $(if $(filter-out 0,$(VAR_COMPRESS) $(ZRAM_KB)),$(RAMCOMP_STAGE))
BOARD = n64/Makefile.indy n64/entry.s n64/early.c n64/ip64
TAR = COPYFILE_DISABLE=1 tar --format ustar
PREFIX = $(N64_INST)/bin/mips64-elf-

.DEFAULT_GOAL := all
.PHONY: all macos package stage upload ip20 board fetch master
.PHONY: native native-n64 native-package native-check-indy native-upload native-ip20
.PHONY: native-board native-fetch native-master native-ido-master native-compare-lboot
.DELETE_ON_ERROR:

# Keep deletion local even if OUT is overridden. SDK archives can unpack
# read-only directories, and staged trees contain links to source directories.
.PHONY: clean
clean:
	@set -e; for dir in out build-indy; do \
	    if test -d "$$dir" && test ! -L "$$dir"; then \
	        find "$$dir" -type d ! -perm -0200 -exec chmod u+w {} +; \
	    fi; \
	done
	rm -rf out build-indy __pycache__
	find n64 hexy -type d -name __pycache__ -prune -exec rm -rf {} +

# Short names stay local even when INDY is set. Share the IDO targets so
# asking for both spellings in a parallel build runs each recipe once.
.PHONY: n64 rom diag-rom measure audit test test-user test-efs
.PHONY: rootfs net-rootfs cart-kit ares-test ares-net ares-io
all: cart-kit
macos: cart-kit
stage upload ido-upload: ido-stage
ip20: ido-ip20
board ido-board: ido-kernel
fetch: ido-fetch
master: ido-master
n64: ido-n64
rom: ido-rom
diag-rom: ido-diag-rom
measure: ido-measure
audit: ido-audit
test: ido-test
test-user: ido-test-user
test-efs: ido-test-efs
rootfs: multi-rootfs
net-rootfs: ido-net-rootfs
cart-kit: ido multi-rootfs
ares-test: ido-ares-test
ares-net: ido-ares-net
ares-io: ido-ares-io

include n64/efs/power.mk
include n64/efs/host.mk

# Both development profiles use the same multiuser prototype.
include n64/dev/profile.mk
.PHONY: usb-rootfs65 ares-usb-full
usb-rootfs65:
	$(MAKE) IRIX65=1 FULL_USB=1 sdk-rootfs
ares-usb-full:
	$(MAKE) IRIX65=1 FULL_USB=1 usb-full-test
DEV_IMAGES = dev-rootfs sdk-rootfs
DEV_TEST_IMAGES = dev-test-rootfs sdk-test-rootfs zram-test-rootfs cc-rss-test-rootfs
DEV_DISK = $(if $(filter $(DEV_TEST_IMAGES),$@),test,irix)
.PHONY: $(DEV_IMAGES) $(DEV_TEST_IMAGES) dev-rom ares-dev ares-sdk
DEV_VAR_KB ?= 1024
DEV_COMPRESS = $(or $(VAR_COMPRESS),1)
DEV_SUFFIX := $(if $(filter 1,$(IRIX65)),65)
DEV_IMAGE := irix-dev$(DEV_SUFFIX)
DEV_ZRAM = $(or $(ZRAM_KB),$(if $(DEV_SUFFIX),2560,1024))
# Only the 6.5 development ROM needs additional space for the SDK linker.
DEV_ZRAM_LIMIT = $(if $(and $(DEV_SUFFIX),$(filter file,$(origin ZRAM_LIMIT_KB))),512,$(ZRAM_LIMIT_KB))
# The 6.5 submake builds every program against its own shared libraries.
DEV_INPUTS = $(if $(DEV_SUFFIX),$(MULTI_CONFIG_INPUTS) $(PROCLAIM_SRC)/.stage $(INPUT_STAGE),$(MULTI_INPUTS))
DEV_TOOLS = $(NET_TOOLS) $(MULTI_TOOLS) $(TERMINFO_FILES)
DEV_USER_TOOLS = $(if $(DEV_SUFFIX),$(patsubst $(OUT)/ip64-user/%,$(OUT)/dev/irix65/ip64-user/%,$(DEV_TOOLS)),$(DEV_TOOLS))
DEV65_GOALS := rootfs65 ares-rootfs65 sdk-rootfs65 sdk-cart-kit65 check-sdk-headers65 ares-sdk65 ares-dev65 ares-libm65
DEV65_GOALS += audio-test-rootfs ares-audio ares-hid ares-usbroot
.PHONY: $(DEV65_GOALS)
ifeq ($(IRIX65),1)
DEV_IMAGES += rootfs65
DEV_TEST_IMAGES += rootfs-test65 audio-test-rootfs
.PHONY: rootfs-test65 irix65-tools
irix65-tools: $(DEV_INPUTS) ido-setup
	$(MAKE) -f n64/dev/irix65/Makefile all $(if $(filter 1,$(FULL_USB)),full-tools)
$(DEV_IMAGES) $(DEV_TEST_IMAGES): irix65-tools $(EFSCAT)
rootfs65 rootfs-test65 audio-test-rootfs: SYSTEM_ONLY = 1
audio-test-rootfs: SYSTEM65_DIR = out/audio
audio-test-rootfs: audio-examples
.PHONY: audio-examples
audio-examples: irix65-tools
	$(MAKE) -f n64/dev/host.mk SYSTEM_ONLY=1 out/dev/inst
	$(MAKE) -f n64/dev/irix65/Makefile audio
ares-audio: audio-test-rootfs ares-tools
	$(MAKE) -f n64/ares/Makefile audio ARES_IMAGE=$(DEV_IMAGE) \
	    EFS=out/audio/test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
DEV65_DIR = $(if $(SYSTEM_ONLY),$(SYSTEM65_DIR),$(SDK_DIR))
ares-hid: rootfs-test65 ares-tools test-hid
	$(MAKE) -f n64/ares/Makefile hid hid-direct ARES_IMAGE=$(DEV_IMAGE) \
	    EFS=$(SYSTEM65_DIR)/test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
ares-usbroot: sdk-test-rootfs ares-tools
	$(MAKE) -f n64/ares/Makefile usbroot ARES_IMAGE=$(DEV_IMAGE) \
	    EFS=$(SDK_DIR)/test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
.PHONY: usb-full-test
usb-full-test: sdk-test-rootfs ares-tools
	$(MAKE) -f n64/ares/Makefile usb-full ARES_IMAGE=$(DEV_IMAGE) \
	    EFS=$(SDK_DIR)/test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
ares-rootfs65: rootfs-test65 ares-tools
	$(MAKE) -f n64/ares/Makefile commands ARES_IMAGE=$(DEV_IMAGE) \
	    EFS=$(SYSTEM65_DIR)/test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
sdk-rootfs65: sdk-rootfs
ares-sdk65: ares-sdk
DEV_CHECKS := ares-dev65 ares-libm65
$(DEV_CHECKS): sdk-test-rootfs
check-sdk-headers65: sdk-test-rootfs
	$(MAKE) -f n64/dev/irix65/Makefile check-headers EFSCAT=$(EFSCAT) \
	    EFS=$(SDK_DIR)/test.efs PROTO=$(SDK_DIR)/test.proto
ares-dev65: check-sdk-headers65
ares-dev65: DEV_CHECK = irix
ares-libm65: DEV_CHECK = libm
else
# Launch one submake so parallel tests share a single dev-rom and test EFS.
.PHONY: dev65
$(DEV65_GOALS): dev65
dev65:
	$(MAKE) IRIX65=1 $(filter $(DEV65_GOALS),$(MAKECMDGOALS))
endif

$(DEV_IMAGES): $(EFS_DIR)/accounts/shadow
$(DEV_TEST_IMAGES): $(EFS_DIR)/test-accounts/shadow
sdk-rootfs sdk-test-rootfs: $(EFSCAT)
$(DEV_IMAGES) $(DEV_TEST_IMAGES): $(MKFS_EFS) $(POWER_STAGE) $(DEV_INPUTS) dev-rom
	$(MAKE) -f n64/dev/host.mk image WITH_N64=$(if $(filter sdk-%,$@),1,0) MKFS_EFS=$(MKFS_EFS) \
	    $(if $(filter audio-test-rootfs,$@),AUDIO_TEST=1 SYSTEM65_DIR=$(SYSTEM65_DIR)) \
	    $(if $(SYSTEM_ONLY),SYSTEM_ONLY=1) \
	    ZRAM_TEST=$(if $(filter zram-%,$@),1,0) \
	    RSS_TEST=$(if $(filter cc-rss-test-rootfs,$@),$(CC_SAMPLE)) \
	    MULTI_PROTO=$(OUT)/multi-root/root.proto KERNEL=$(OUT)/$(DEV_IMAGE).unix EOE_ROOT=$(EOE_ROOT) \
	    MULTI_FILES="$(NET_CONFIG) $(MULTI_CONFIG) $(DEV_USER_TOOLS) $(filter %/shadow,$^)" \
	    DISK=$(DEV_DISK)
	$(if $(filter sdk-% rootfs65 rootfs-test65,$@),$(EFSCAT) --space $(or $(DEV65_DIR),$(SDK_DIR))/$(DEV_DISK).efs)
ifeq ($(IRIX65),1)
	$(MAKE) -f n64/dev/irix65/Makefile verify EFS=$(DEV65_DIR)/$(DEV_DISK).efs SYSTEM_ONLY=$(SYSTEM_ONLY) \
	    EFSCAT=$(EFSCAT) KERNEL=$(OUT)/$(DEV_IMAGE).unix $(if $(filter audio-test-rootfs,$@),AUDIO_TEST=1)
endif
	@echo 'Login passwords in $(dir $(filter %/shadow,$^))passwords'

# The two kernels have different /var limits and may be built in parallel.
dev-rom: ido-setup out/usbecm.c $(USBH_STAGE) out/cartstore.o out/rom_restart.o $(INPUT_STAGE) $(FONT) \
    $(if $(filter-out 0,$(DEV_COMPRESS) $(DEV_ZRAM)),$(RAMCOMP_STAGE))
	$(MAKE) ido-rom ido-fetch VAR_KB=$(DEV_VAR_KB) VAR_COMPRESS=$(DEV_COMPRESS) ZRAM_KB=$(DEV_ZRAM) ZRAM_LIMIT_KB=$(DEV_ZRAM_LIMIT) \
	    IDO_IMAGE=$(DEV_IMAGE) IDO_DIR=out/ido-dev$(DEV_SUFFIX)-$(IDO_HEADERS)

.PHONY: ares-power
ares-power: ido-rom ido-rootfs ares-tools $(EFSCAT) $(if $(filter 1,$(CART_USB)),$(EFS_DIR)/multi-test.efs)
	$(MAKE) -f n64/ares/Makefile power ARES_IMAGE=$(IDO_IMAGE) EFSCAT=$(EFSCAT) \
	    EFS=$(EFS_DIR)/irix.efs POWER_MULTI=$(EFS_DIR)/multi-test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords

.PHONY: ares-romfs
ares-romfs: ido-rom ido-rootfs ares-tools $(MKFS_EFS) $(EFSCAT)
	$(MAKE) -f n64/dev/host.mk image WITH_N64=0 CART_TEST=1 MKFS_EFS=$(MKFS_EFS)
	$(MAKE) -f n64/ares/Makefile romfs-test ARES_IMAGE=$(IDO_IMAGE) EFSCAT=$(EFSCAT) EFS=$(EFS_DIR)/irix.efs

ares-dev: dev-test-rootfs
ares-sdk: sdk-test-rootfs
CONSOLE_TESTS = ares-commands ares-sdk-commands ares-ftp ares-sdk-ftp
.PHONY: $(CONSOLE_TESTS)
ares-commands ares-ftp: ido-rom $(EFS_DIR)/multi-test.efs
ares-sdk-commands ares-sdk-ftp: sdk-test-rootfs
$(CONSOLE_TESTS): ares-tools
	$(MAKE) -f n64/ares/Makefile $(lastword $(subst -, ,$@)) ARES_MULTI=$(EFS_DIR)/test-accounts/passwords \
	    $(if $(filter ares-sdk-%,$@),ARES_IMAGE=$(DEV_IMAGE) EFS=$(SDK_DIR)/test.efs,ARES_IMAGE=$(IDO_IMAGE) EFS=$(EFS_DIR)/multi-test.efs)
.PHONY: ares-zram
ares-zram: zram-test-rootfs ares-tools
	$(MAKE) -f n64/ares/Makefile development ARES_IMAGE=irix-dev DEV=out/dev/zram \
	    ARES_MULTI=$(EFS_DIR)/test-accounts/passwords ZRAM_TEST=1 DEV_VAR_KB=$(DEV_VAR_KB)

# Stage the shared kernel and installer inputs serially. The two ares
# instances can then run concurrently with separate test cartridges.
CC_SAMPLE ?= deroff
.PHONY: ares-cc-rss
ares-cc-rss: ares-tools $(EFSCAT)
	$(MAKE) cc-rss-test-rootfs COMPILER=ido71 DEV_VAR_KB=$(DEV_VAR_KB)
	$(MAKE) cc-rss-test-rootfs COMPILER=mipspro73 DEV_VAR_KB=$(DEV_VAR_KB)
	$(MAKE) -f $(IDO_MK) IDO_DIR=out/ido-dev-$(IDO_HEADERS) out/ido-dev-$(IDO_HEADERS)/rss-layout.h
	$(MAKE) -f n64/ares/Makefile rss-ido71 rss-mipspro73 ARES_IMAGE=irix-dev \
	    ARES_MULTI=$(EFS_DIR)/test-accounts/passwords DEV_VAR_KB=$(DEV_VAR_KB) \
	    RSS_LAYOUT=out/ido-dev-$(IDO_HEADERS)/rss-layout.h CC_SAMPLE=$(CC_SAMPLE) EFSCAT=$(EFSCAT)

ares-dev ares-sdk $(DEV_CHECKS): ares-tools
	$(MAKE) -f n64/ares/Makefile development ARES_IMAGE=$(DEV_IMAGE) \
	    ARES_MULTI=$(EFS_DIR)/test-accounts/passwords \
	    WITH_N64=$(if $(filter ares-dev,$@),0,1) DEV_VAR_KB=$(DEV_VAR_KB) DEV_CHECK="$(DEV_CHECK)"

.PHONY: ares-initstate ares-sdk-initstate
ares-initstate: ido-rom $(EFS_DIR)/multi-test.efs
ares-sdk-initstate: sdk-test-rootfs
ares-initstate ares-sdk-initstate: ares-tools
	$(MAKE) -f n64/ares/Makefile initstate ARES_MULTI=$(EFS_DIR)/test-accounts/passwords \
	    $(if $(filter ares-sdk-initstate,$@),ARES_IMAGE=$(DEV_IMAGE) EFS=$(SDK_DIR)/test.efs,ARES_IMAGE=$(IDO_IMAGE) EFS=$(EFS_DIR)/multi-test.efs)

PROCLAIM_FILES = dhclient.c funcs.c dhc0.c ui0.c bitswap.c dhcp.h dhcp_common.h
PROCLAIM_INPUTS = $(addprefix $(PROCLAIM_SRC)/,$(PROCLAIM_FILES) ip64.h)
$(PROCLAIM_SRC)/.stage: $(addprefix orig/eoe/cmd/proclaim/,$(PROCLAIM_FILES)) n64/user/ip64.h n64/user/proclaim.patch
	mkdir -p $(@D)
	cp -f $(filter %.c %.h,$^) $(@D)/
	chmod u+w $(@D)/dhclient.c
	git apply --directory=$(@D) --whitespace=error n64/user/proclaim.patch
	touch $@

.PHONY: route proclaim ntpdate hostname syslogd inetd telnetd user-runtime user-caps user-mac server-runtime terminals process-tools monitors
user-caps: user-runtime
	$(MAKE) -f n64/user/Makefile out/ip64-user/cap_acquire.o out/ip64-user/cap_posix.o out/ip64-user/compat/ctype.h out/ip64-user/sysctl.o

user-mac: user-caps
	$(MAKE) -f n64/user/Makefile mac-runtime out/ip64-user/compat/sys/procfs.h

server-runtime: user-mac
	$(MAKE) -f n64/user/Makefile server-runtime

route hostname telnetd: user-caps
.PHONY: netstat
process-tools terminals monitors netstat: user-mac
monitors: $(INPUT_STAGE)
inetd syslogd: server-runtime
process-tools hostname syslogd inetd telnetd monitors netstat:
	$(MAKE) -f n64/user/Makefile $@
terminals: $(INPUT_STAGE)
	$(MAKE) -f n64/user/Makefile terminals
user-runtime: ido-setup
	$(MAKE) -f n64/user/Makefile runtime

.PHONY: usb-test-program
usb-test-program: user-runtime
	$(MAKE) -f n64/user/Makefile out/ip64-user/umass-test out/ip64-user/volume-test

proclaim: $(PROCLAIM_SRC)/.stage
route proclaim ntpdate: user-runtime
	$(MAKE) -f n64/user/Makefile $@

$(OUT) $(OUT)/native:
	mkdir -p $@

$(OUT)/usbecm.c: $(USB_SRC) n64/ip64/usbecm.patch Makefile | $(OUT)
	cp $< $(OUT)/n64cart_usbnet.c
	git apply --directory=$(OUT) -p4 --whitespace=nowarn n64/ip64/usbecm.patch
	mv $(OUT)/n64cart_usbnet.c $@
	grep -q '^usbn_hw_init(' $@
	grep -q 'n64_irq_mask |= 0x0801' $@

USBH_FILES = usb.h usb_desc.h usb_limits.h usbvar.h usbdi.h usb_hcd.h usb_task.h uhub.h \
             usb_subr.c usb_task.c usb_core.c uhub.c umass.h umassvar.h umass.c umass_bbb.c usbhid.h
USBH_SRC = $(addprefix $(IP64_SYS_SRC)/usb/,$(USBH_FILES))
USBH_INPUT = $(addprefix $(IP64_SYS_SRC)/input/,kbd.h kbdmap.c)
DISK_FILES = $(addprefix $(IP64_SYS_SRC)/disk/,disk.h disk.c disk_subr.c)
FAT_FILES = $(addprefix $(IP64_SYS_SRC)/fs/fat/,fat.h fat_vfs.c fat_subr.c)
$(USBH_STAGE): Makefile $(USBH_SRC) $(USBH_INPUT) $(DISK_FILES) $(FAT_FILES) \
              n64/ip64/usbdesc.patch n64/ip64/umass.patch n64/ip64/partition.patch n64/ip64/fat.patch | $(OUT)
	mkdir -p $(@D)/usb $(@D)/disk $(@D)/fs/fat $(@D)/input
	cp $(USBH_INPUT) $(@D)/input/
	cp $(USBH_SRC) $(@D)/usb/
	cp $(DISK_FILES) $(@D)/disk/
	cp $(FAT_FILES) $(@D)/fs/fat/
	git apply --directory=$(@D) --whitespace=error n64/ip64/partition.patch n64/ip64/fat.patch
	git apply --directory=$(@D) --whitespace=error n64/ip64/usbdesc.patch
	git apply --directory=$(@D) --whitespace=error n64/ip64/umass.patch
	touch $@

$(INPUT_STAGE): $(INPUT_SRC) n64/ip64/joybus.patch Makefile | $(OUT)
	mkdir -p $(@D)/machine
	cp $(filter %.c,$^) $(@D)/
	cp $(filter %.h,$^) $(@D)/machine/
	git apply --directory=$(@D) --whitespace=error n64/ip64/joybus.patch
	touch $@

$(RAMCOMP_STAGE): $(IP64_SYS_SRC)/disk/ramcomp.c $(IP64_SYS_SRC)/disk/ramcomp.h n64/ip64/ramcomp.patch Makefile | $(OUT)
	mkdir -p $(@D)/disk
	cp $(filter %.c %.h,$^) $(@D)/disk/
	git apply --directory=$(@D) --whitespace=error n64/ip64/ramcomp.patch
	touch $@

# Keep the native working directory layout on IRIX. Only the named
# helpers and shared sources go into the root of the transfer archive.
NATIVE_FILES = -C "$(CURDIR)/n64/common" $(SHARED) -C "$(CURDIR)/n64/native" $(NATIVE_HELPERS)
native-package: package
package: $(BOARD) | $(OUT)
	$(TAR) -czf $(OUT)/indy.tgz $(BOARD) -C orig $(INPUTS) $(NATIVE_FILES) $(IP20_HELPERS)

native-check-indy:
	@test -n "$(INDY)" || { echo 'Set INDY to the SSH destination' >&2; exit 1; }

# A fresh directory prevents a partial install over an existing build.
native-upload: native-check-indy native-package
	$(SSH) "$(INDY)" 'mkdir $(TREE) && cd $(TREE) && gzip -dc | tar xmf - && chmod -R u+w irix eoe' < $(OUT)/indy.tgz

native-ip20: native-check-indy
	$(SSH) "$(INDY)" 'cd $(TREE) && bash build'

native-board: native-check-indy $(BOARD) $(OUT)/usbecm.c $(USBH_STAGE) $(OUT)/cartstore.o $(OUT)/rom_restart.o $(INPUT_STAGE) $(RAMCOMP_INPUT) $(FONT)
	$(TAR) -cf - $(BOARD) $(OUT)/usbecm.c $(OUT)/usbh $(OUT)/cartstore.o $(OUT)/rom_restart.o $(OUT)/input $(dir $(RAMCOMP_INPUT)) $(NATIVE_FILES) -C "$(dir $(FONT))" font.h | \
	    $(SSH) "$(INDY)" 'cd $(TREE) && tar xmf - && bash n64/ip64/build $(CART_POLL) $(CART_USB) $(VAR_KB) $(or $(VAR_COMPRESS),0) $(or $(ZRAM_KB),0) $(ZRAM_LIMIT_KB)'

native-fetch: native-check-indy | $(OUT)
	$(SSH) "$(INDY)" 'cd $(REMOTE) && gzip -1c unix.n64' > $(OUT)/kernel.gz
	gzip -dc $(OUT)/kernel.gz > $(OUT)/unix.n64.tmp
	mv $(OUT)/unix.n64.tmp $(OUT)/unix.n64

# Fetch the native kernel before resolving the ROM's out/unix.n64 dependency.
native-n64: NATIVE_TARGET = native-rom
native: NATIVE_TARGET = native-cart-kit
native-n64 native: native-board
	$(MAKE) native-fetch
	$(MAKE) $(NATIVE_TARGET)

# Offline IP64 path. Keep the native Indy kernel, ROM and fixtures intact.
IDO_HEADERS ?= 62
IDO_IMAGE ?= irix-ido$(IDO_HEADERS)
IDO_DIR = out/ido-$(IDO_HEADERS)
IDO_OUT = $(IDO_DIR)/out
IDO_MK = n64/ido/Makefile
IDO_MODE = CART_POLL=$(CART_POLL) CART_USB=$(CART_USB) VAR_KB=$(VAR_KB) VAR_COMPRESS=$(or $(VAR_COMPRESS),0)
IDO_MODE += ZRAM_KB=$(or $(ZRAM_KB),0) ZRAM_LIMIT_KB=$(ZRAM_LIMIT_KB)
.PHONY: ido ido-setup ido-stage ido-upload ido-ip20 ido-master ido-kernel ido-board ido-fetch
.PHONY: ido-n64 ido-rom ido-diag-rom ido-measure ido-audit
.PHONY: native-rom native-diag-rom native-measure native-audit
.PHONY: lboot check-lboot compare-lboot check-ip20
lboot:
	$(MAKE) -f $(IDO_MK) lboot

check-lboot: ido-master
	$(MAKE) -f $(IDO_MK) test-sysgen

compare-lboot: ido-master
	$(MAKE) -f $(IDO_MK) $(if $(REFERENCE),compare-sysgen,verify-sysgen)

native-compare-lboot: ido-master
	$(MAKE) -f $(IDO_MK) compare-sysgen

ido-setup:
	$(MAKE) -f $(IDO_MK) setup

ido-stage:
	$(MAKE) -f $(IDO_MK) stage

ido-ip20: ido-setup
	$(MAKE) -f $(IDO_MK) IDO_TARGET=IP20 baseline

check-ip20: ido-ip20
	$(MAKE) -f $(IDO_MK) IDO_TARGET=IP20 verify-sysgen

# Optional IRIX reference for comparing generated tables.
native-ido-master: native-master
native-master: native-check-indy | $(OUT)/native
	$(SSH) "$(INDY)" 'cd $(TREE)/ip64/root/usr/sysgen/IP64O32boot && cat master.c' > $(NATIVE_MASTER).tmp
	grep -q '^int nedt = 0;' $(NATIVE_MASTER).tmp
	grep -q 'iprdstrategy' $(NATIVE_MASTER).tmp
	grep -q 'ipcuinfo' $(NATIVE_MASTER).tmp
	mv $(NATIVE_MASTER).tmp $(NATIVE_MASTER)

# Share preparation when several local goals are requested together. Resolve
# the staged source prerequisites in a submake after the tree exists.
ido-master: ido-setup ido-stage lboot out/usbecm.c $(USBH_STAGE) out/cartstore.o out/rom_restart.o $(INPUT_STAGE) $(RAMCOMP_INPUT) $(FONT)
	$(MAKE) -f $(IDO_MK) master $(IDO_MODE)

ido-kernel: ido-master
	$(MAKE) -f $(IDO_MK) $(IDO_OUT)/unix.n64 $(IDO_MODE)

ido-fetch: ido-kernel
	install -m 600 $(IDO_OUT)/unix.n64 $(OUT)/$(IDO_IMAGE).unix

# Inspect the linked kernel before packaging. Both builds use the same checks.
ido-audit ido-measure: KERNEL_DIR = $(IDO_OUT)
ido-audit ido-measure: ido-kernel
native-audit native-measure: KERNEL_DIR = $(OUT)
native-audit native-measure: $(OUT)/unix.n64

ido-measure native-measure:
	$(PREFIX)readelf -hl $(KERNEL_DIR)/unix.n64
	$(PREFIX)size $(KERNEL_DIR)/unix.n64

# Preserve the matching symbol file for EPC/RA samples from the console.
define export_pair
	install -m 600 $(1)/irix.z64 $(OUT)/$(2).z64
	install -m 600 $(1)/diag.elf $(OUT)/$(2).elf
endef

ido ido-n64: ido-rom
ido-rom: ido-audit
	$(MAKE) -C $(IDO_OUT) -f ../n64/Makefile all diag.elf
	$(call export_pair,$(IDO_OUT),$(IDO_IMAGE))

ido-diag-rom: ido-rom
	$(call export_pair,$(IDO_OUT),$(or $(DIAG_NAME),$(IDO_IMAGE)-diag))

native-rom: $(OUT)/unix.n64
	$(MAKE) -C $(OUT) -f ../n64/Makefile all

native-diag-rom: native-rom native-audit
	$(MAKE) -C $(OUT) -f ../n64/Makefile diag.elf
	$(call export_pair,$(OUT),$(or $(DIAG_NAME),irix-diag))

# Each local group owns distinct logs and stages only its own QEMU inputs.
.PHONY: ido-test ido-test-core ido-test-user ido-test-efs
ido-test: ido-test-core ido-test-efs ido-test-user test-cart test-varcomp
ido-test-core: ido-rom
	$(MAKE) -C $(IDO_OUT) -f ../n64/Makefile test MODES="$(CORE_MODES)"

ido-test-efs: ido-rom $(EFS_DIR)/flash.bin
	cp $(EFS_DIR)/flash.bin $(IDO_OUT)/
	$(MAKE) -C $(IDO_OUT) -f ../n64/Makefile test MODES=5

ido-test-user: ido-rom $(EFS_DIR)/user.bin
	cp $(EFS_DIR)/user.bin $(EFS_DIR)/init $(IDO_OUT)/
	$(MAKE) -C $(IDO_OUT) -f ../n64/Makefile test MODES="$(USER_MODES)"

# Only the native tests depend on the availability of Indy fixtures.
.PHONY: native-test native-test-user native-test-efs
CORE_MODES = 0 1 2 3 $(if $(filter 0,$(CART_POLL)),4)
MODES = $(CORE_MODES)
ifneq ($(strip $(INDY)$(wildcard $(OUT)/probe.efs)),)
MODES += 5
native-test: $(OUT)/flash.bin
endif

USER_MODES = 6 $(if $(filter 0,$(CART_POLL)),7) 8
ifneq ($(strip $(INDY)$(wildcard $(OUT)/rootfs.tgz)),)
MODES += $(USER_MODES)
native-test: $(OUT)/user.bin $(OUT)/init
endif

native-test: native-rom test-cart native-audit
	$(MAKE) -C $(OUT) -f ../n64/Makefile test MODES="$(MODES)"
	@if ! test -f $(OUT)/probe.efs; then echo "EFS mount skipped. Run make native-test-efs INDY=user@indy once to generate a fixture."; fi
	@if ! test -f $(OUT)/rootfs.tgz; then echo "Userspace skipped. Run make native-test-user INDY=user@indy once to generate a root image."; fi

native-test-user: native-rom native-audit native-rootfs $(OUT)/user.bin
	$(MAKE) -C $(OUT) -f ../n64/Makefile test MODES="$(USER_MODES)"

native-test-efs: native-rom native-audit $(OUT)/flash.bin
	$(MAKE) -C $(OUT) -f ../n64/Makefile test MODES=5

N64CART ?= $(HOME)/Work/N64/N64cart
ROMFS = $(N64CART)/fw/romfs

# Reuse ReBSD's IPL2 register setup and SP DMEM copy for both kernel builds.
$(OUT)/rom_restart.o: $(N64_SRC)/rom_restart.S Makefile | $(OUT)
	$(PREFIX)gcc -EB -mabi=32 -mips3 -G0 -mno-abicalls -fno-pic -c $< -o $@

# The unmodified N64cart library needs C99. Both kernel linkers consume
# the same freestanding MIPS II o32 object, with no newlib dependencies.
$(OUT)/cartstore.o: n64/ip64/cartstore.c n64/ip64/cartstore.h n64/ip64/cart.h \
    $(ROMFS)/romfs.c $(ROMFS)/romfs.h $(ROMFS)/romfs_flash.h Makefile | $(OUT)
	$(PREFIX)gcc -std=c99 -Os -EB -mabi=32 -mips2 -G0 -mno-abicalls -fno-pic \
	    -ffreestanding -fno-builtin -fno-stack-protector -I$(ROMFS) -c $< -o $@
	$(PREFIX)readelf -h $@ | grep -E 'Flags:.*o32, mips2'
CART_DIR = $(OUT)/n64cart
KIT_ROM = $(OUT)/irix.z64
KIT_ROOT = $(OUT)/irix.efs
KIT_NAME = irix
KIT_BYTES = 4194304

# Stage only the two ROMFS files. Never write a device or ship a QEMU fixture.
KITS = native-cart-kit ido-cart-kit multi-cart-kit cart-kit
ifeq ($(IRIX65),1)
KITS += sdk-cart-kit65
sdk-cart-kit65: sdk-rootfs65
sdk-cart-kit65: CART_DIR = $(SDK_DIR)/n64cart
sdk-cart-kit65: KIT_NAME = irix-sdk
sdk-cart-kit65: KIT_ROM = $(OUT)/$(DEV_IMAGE).z64
sdk-cart-kit65: KIT_ROOT = $(SDK_DIR)/irix.efs
sdk-cart-kit65: KIT_BYTES = $$(( $(SDK_ROOTFS_KB) * 1024 ))
endif
.PHONY: $(KITS)
multi-cart-kit: CART_DIR = $(EFS_DIR)/multi-cart
cart-kit multi-cart-kit: KIT_BYTES = $(MULTI_BYTES)
cart-kit multi-cart-kit: KIT_ROM = $(OUT)/$(IDO_IMAGE).z64
cart-kit multi-cart-kit: KIT_ROOT = $(EFS_DIR)/multi.efs
multi-cart-kit: ido multi-rootfs
cart-kit ido-cart-kit: CART_DIR = $(EFS_DIR)/n64cart
ido-cart-kit: KIT_ROM = $(OUT)/$(IDO_IMAGE).z64
ido-cart-kit: KIT_ROOT = $(EFS_DIR)/irix.efs
ido-cart-kit: ido $(EFS_DIR)/user.bin
native-cart-kit: native-rom native-audit native-rootfs $(OUT)/user.bin
$(KITS):
	@test "$$(od -An -tx1 -N4 $(KIT_ROM) | tr -d '[:space:]')" = 80371240
	@test "$$(wc -c < $(KIT_ROOT))" -eq $(KIT_BYTES)
	install -d -m 700 $(CART_DIR)
	install -m 600 $(KIT_ROM) $(CART_DIR)/$(KIT_NAME).z64
	install -m 600 $(KIT_ROOT) $(CART_DIR)/$(KIT_NAME).efs
	cd $(CART_DIR) && shasum -a 256 $(KIT_NAME).z64 $(KIT_NAME).efs > SHA256SUMS && shasum -a 256 -c SHA256SUMS

.PHONY: test-cart check-patches
# Rehearse the Indy patch order on private copies of only the touched files.
IRIX_PATCHES = $(addprefix n64/common/,$(filter %.patch,$(SHARED))) n64/ip64/platform.patch n64/ip64/board.patch
CHECK = $(OUT)/patch-check
check-patches: $(POWER_STAGE) $(INPUT_STAGE) $(USBH_STAGE) $(RAMCOMP_STAGE) $(IRIX_PATCHES) $(OUT)/usb-host.c $(OUT)/multi-root/root.proto $(OUT)/usb-test/root.proto $(PROCLAIM_SRC)/.stage
	$(MAKE) -f n64/dev/irix65/Makefile disk-sources DISKOBJ=$(CHECK)/disk
	git apply --check --whitespace=error --directory=orig/eoe/cmd/initpkg/init.d n64/efs/sysetup.patch
	git apply --check --whitespace=error --directory=orig/eoe/cmd/mv n64/dev/irix65/mv.patch
	git apply --check --whitespace=error --directory=orig/eoe/lib/libdisk/src n64/dev/irix65/mountinfo.patch
	git apply --check --whitespace=error --directory=orig/eoe/cmd/login n64/user/login.patch
	git apply --check --whitespace=error --directory=orig/eoe/cmd/bsd/telnetd n64/user/telnetd.patch
	git apply --check --whitespace=error --directory=orig/eoe/cmd/bsd n64/user/w.patch
	git apply --check --whitespace=error --directory=orig/irix/cmd/bsd/netstat n64/user/netstat.patch
	git apply --check --whitespace=error --directory=orig/eoe/cmd/suattr n64/user/suattr.patch
	git apply --check --whitespace=error --directory=orig/irix/lib/libc/src/mls n64/user/mac_util.patch n64/user/mac_cleared.patch
	mkdir -p $(CHECK)
	git apply --numstat $(IRIX_PATCHES) > $(CHECK)/files
	@set -e; while read added deleted file; do \
	    mkdir -p "$(CHECK)/$${file%/*}"; \
	    install -m 644 "orig/$$file" "$(CHECK)/$$file"; \
	done < $(CHECK)/files
	@set -e; for patch in $(IRIX_PATCHES); do \
	    echo "Applying $$patch"; \
	    git apply --directory=$(CHECK) --whitespace=error "$$patch"; \
	done

$(OUT)/test-root: n64/tests/root.c n64/ip64/romfs.c n64/ip64/cart.h n64/ip64/bootenv.h $(ROMFS)/romfs.c $(ROMFS)/romfs.h | $(OUT)
	$(CC) -std=c99 -In64/ip64 -I$(ROMFS) n64/tests/root.c n64/ip64/romfs.c $(ROMFS)/romfs.c -o $@

$(OUT)/user.bin: $(OUT)/irix.efs $(OUT)/test-root
	umask 077; $(OUT)/test-root $< $@

$(OUT)/flash.bin: $(OUT)/probe.efs $(OUT)/test-root
	$(OUT)/test-root $< $@

$(OUT)/usb-host.c: $(OUT)/usbecm.c n64/tests/usb.patch
	mkdir -p $(OUT)/usb-test
	cp $< $(OUT)/usb-test/usbecm.c
	git apply --directory=$(OUT)/usb-test --whitespace=nowarn n64/tests/usb.patch
	mv $(OUT)/usb-test/usbecm.c $@

.PHONY: test-hid
test-hid: | $(OUT)
	$(CC) -std=c99 -Wall -Wextra -Werror -In64/ip64 n64/tests/hid.c \
	    n64/ip64/hidreport.c -o $(OUT)/test-hid
	$(OUT)/test-hid

.PHONY: test-varcomp
test-varcomp: $(RAMCOMP_STAGE)
	$(CC) -std=gnu99 -O2 -Wall -Wextra -Werror -DIP64_VAR_KB=$(DEV_VAR_KB) \
	    -Iout/ramcomp -In64/ip64 n64/tests/varcomp.c -o $(OUT)/test-varcomp
	$(OUT)/test-varcomp

# Recent N64cart checkouts also supply the manager's host-testable SRAM encoder.
MANAGER_ENV := $(wildcard $(N64CART)/rom/src/core/bootenv.c)
test-cart: test-hid $(OUT)/usb-host.c $(USBH_STAGE) $(OUT)/test-root $(FONT) | $(OUT)
	$(CC) -std=c99 -Wall -Wextra -Werror -In64/ip64 -idirafter "$(dir $(FONT))" n64/tests/video.c -o $(OUT)/test-video
	$(OUT)/test-video
	$(CC) -std=c99 -Wall -Wextra -Werror -In64/ip64 n64/tests/bootenv.c \
	    $(if $(MANAGER_ENV),-DBOOTENV_HOST_TEST -I$(N64CART)/rom/src $(MANAGER_ENV)) -o $(OUT)/test-bootenv
	$(OUT)/test-bootenv
	$(CC) -std=c99 -Wall -Wextra -Werror -In64/ip64 n64/tests/cart.c -o $(OUT)/test-cart
	$(OUT)/test-cart
	$(CC) -std=c99 -Wall -Wextra -Werror -In64/ip64 n64/tests/efs-write.c -o $(OUT)/test-efs-write
	$(OUT)/test-efs-write
	$(CC) -std=c99 -Wall -Wextra -Werror -In64/ip64 n64/tests/flash.c -o $(OUT)/test-flash
	$(OUT)/test-flash
	$(OUT)/test-root
	$(CC) -std=c99 -I$(ROMFS) -In64/ip64 n64/tests/cartstore.c n64/ip64/cartstore.c n64/ip64/romfs.c -o $(OUT)/test-store
	$(OUT)/test-root --fixture | $(OUT)/test-store
	$(CC) -std=gnu99 -In64/ip64 -I$(OUT) n64/tests/usb.c -o $(OUT)/test-usb
	$(OUT)/test-usb
	$(CC) -std=gnu99 -Wall -Wextra -Werror -Wno-unused-parameter -In64/ip64 n64/tests/usbn.c -o $(OUT)/test-usbn
	$(OUT)/test-usbn

ido-audit native-audit:
	$(PREFIX)nm -a $(KERNEL_DIR)/unix.n64 > $(KERNEL_DIR)/symbols
	$(PREFIX)objdump -dz --disassemble=resume $(KERNEL_DIR)/unix.n64 | awk -f n64/tests/resume.awk
	@set -e; for sym in n64_start initmasterpda meminit sthread0_init main VEC_int intr ip64_checkpoint kvpalloc clock timein fastick_maint p0init p0 sd_init newproc proc1 systrap exece elfexec getpid ipcuopen ipcu_rsrv ipcu_wsrv ipcuinfo ipjbioctl ipjbread n64_si_exec ip64_read_bootenv stty_ldinfo sched hwgraph_init vfs_mountroot vfs_mounthwgfs iprdstrategy ip64_root_probe usbn_hw_init usbnattach ether_attach ether_input n64_cart_irq n64_uart_control startrtclock_r4000 efs_bmap; do \
	    grep -q " $$sym\$$" $(KERNEL_DIR)/symbols || { echo "Missing $$sym"; exit 1; }; done
	@! grep -E ' (wd93_init|wd93intr|scsi_init|dksc(open|strategy)|arcs_load|arcs_setuproot|startrtclock_8254|ecc_exception|VdmaInit|vme_init|handle_vce|_r4600sc_enable_scache|duopen|zduart|lance_init|mcparity)$$' $(KERNEL_DIR)/symbols
	@! grep -E ' (n64_p0_entry|n64_first_panic|ip64_(p0_enabled|bad_vfn|stack_rotor|init_trace|vm_step|hw_step|rx_stage))$$' $(KERNEL_DIR)/symbols

# Only format a newly created regular file in a private directory on the Indy.
$(OUT)/probe.efs: n64/tests/efs.proto | $(OUT)
	@$(MAKE) native-check-indy
	$(SSH) "$(INDY)" 'set -e; umask 077; cd $(TREE)/ip64; mkdir efs-test-$$$$; cd efs-test-$$$$; \
	    cat > proto; echo IP64 > stamp; dd if=/dev/zero of=probe.efs bs=65536 count=16; \
	    /sbin/mkfs_efs -q probe.efs 2048 128 1 32 512 1 1 proto >&2; gzip -c probe.efs' < $< > $@.gz
	gzip -dc $@.gz > $@.tmp
	test "$$(wc -c < $@.tmp)" -eq 1048576
	mv $@.tmp $@

# Keep the installed SGI executables in the private build areas only.
.PHONY: native-rootfs native-net-rootfs
native-rootfs: $(OUT)/irix.efs $(OUT)/init
native-net-rootfs: $(OUT)/net.efs

# Keep the hardware baseline and the network test in separate EFS files.
$(OUT)/net-root/root.proto: n64/ip64/root.proto n64/tests/net-root.patch | $(OUT)
	mkdir -p $(@D)
	cp $< $@
	git apply --directory=$(@D) --whitespace=error n64/tests/net-root.patch

# Switching DHCP must invalidate a cached native image even when both
# source inittabs predate the archive.
$(OUT)/net-root/inittab: $(NET_INIT) efs-force
	mkdir -p $(@D)
	cmp -s $< $@ || cp $< $@

$(OUT)/rootfs.tgz: n64/ip64/root.proto
$(OUT)/net-rootfs.tgz: $(OUT)/net-root/root.proto $(NET_CONFIG) $(OUT)/net-root/inittab $(PROCLAIM_SRC)/.stage
$(OUT)/rootfs.tgz $(OUT)/net-rootfs.tgz: $(POWER_STAGE) n64/efs/inittab.power | $(OUT)
	@$(MAKE) native-check-indy
	umask 077; $(TAR) -cf - $(if $(filter %.stage,$^),$(NET_CONFIG) $(PROCLAIM_INPUTS)) -C $(dir $<) root.proto $(if $(filter %.stage,$^),inittab) \
	    -C $(abspath n64/efs) inittab.power -C $(abspath $(POWER_DIR)) $(notdir $(POWER_SCRIPTS)) | \
	    $(SSH) "$(INDY)" 'set -e; umask 077; cd $(TREE)/ip64; mkdir root-$$$$; cd root-$$$$; \
	    $(if $(filter %.stage,$^),mkdir -p n64/efs $(PROCLAIM_SRC);) \
	    tar xmf -; mv root.proto proto; if test -f n64/efs/netstart; then \
	        cp $(NET_CONFIG) .; cp /usr/etc/route route; \
	        cd $(PROCLAIM_SRC); cc -32 -mips2 -O2 -o ../../proclaim $(filter %.c,$(PROCLAIM_FILES)) >&2; cd ../..; \
	    else echo "is:s:initdefault:" > inittab; fi; \
	    cat inittab.power >> inittab; cp /sbin/sync /sbin/sleep /sbin/uadmin .; \
	    cp /sbin/init init; echo "TZ=UTC0" > TIMEZONE; \
	    cksum init /sbin/sh /sbin/sulogin >&2; dd if=/dev/zero of=irix.efs bs=65536 count=64; \
	    /sbin/mkfs_efs irix.efs $(if $(filter %.stage,$^),$(NET_GEOMETRY),$(EFS_GEOMETRY)) proto >&2; \
	    tar cf root.tar irix.efs init; gzip -c root.tar' > $@.tmp
	mv $@.tmp $@

$(OUT)/net.efs: $(OUT)/net-rootfs.tgz
$(OUT)/irix.efs: $(OUT)/rootfs.tgz
$(OUT)/irix.efs $(OUT)/net.efs:
	umask 077; tar -xzOf $< irix.efs > $@.tmp
	test "$$(wc -c < $@.tmp)" -eq 4194304
	mv $@.tmp $@

$(OUT)/init: $(OUT)/rootfs.tgz
	umask 077; tar -xzOf $< init > $@.tmp
	test -s $@.tmp
	mv $@.tmp $@

# Headless VR4300 integration tests. ARES_IMAGE is a basename in out/.
.PHONY: ido-ares-test ido-ares-io ido-ares-net
.PHONY: ares ares-tools ares-fetch native-ares-test native-ares-net native-ares-io
ares:
	$(MAKE) -f n64/ares/Makefile all

# Build shared tools once before parallel suites start their own submakes.
ares-tools: ares
	$(MAKE) -f n64/ares/Makefile out/ip64-ares/pack

# Explicit inputs select an existing ROM/ELF pair or EFS image. Repack a
# custom EFS even if its timestamp predates the previous custom image.
local_ares_args = ARES_IMAGE=$(or $(ARES_IMAGE),$(IDO_IMAGE)) \
    $(if $(EFS),-W "$(EFS)",EFS=$(EFS_DIR)/$(1).efs) \
    FLASH=$(or $(FLASH),$(if $(EFS),out/ip64-ares/cart-custom$(2).bin,$(EFS_DIR)/cart$(2).bin))
ido-ares-test ido-ares-io: ARES_ARGS = $(call local_ares_args,irix)
.PHONY: ares-multi ares-sdk-multi
.PHONY: ares-usbhost ares-umass ares-volumes ares-sdk-volumes
.PHONY: ares-uart
ares-uart: ido-rom $(EFS_DIR)/multi-test.efs ares-tools
	$(MAKE) -f n64/ares/Makefile uart-0 uart-1 uart-2 ARES_IMAGE=$(IDO_IMAGE) \
	    MULTI_EFS=$(EFS_DIR)/multi-test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
ares-sdk-volumes: sdk-test-rootfs $(EFS_DIR)/probe.efs $(EFSCAT) ares-tools
	$(MAKE) -f n64/ares/Makefile usbh-shell $(if $(DEV_SUFFIX),usbh-admin) ARES_IMAGE=$(DEV_IMAGE) \
	    MULTI_EFS=$(SDK_DIR)/test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords
ares-usbhost: $(EFS_DIR)/multi-test.efs
ares-usbhost ares-volumes: $(EFS_DIR)/probe.efs $(EFSCAT)
ares-usbhost ares-umass ares-volumes: ido-rom ido-rootfs $(USB_TEST_EFS) ares-tools
	@test "$(CART_USB)" = 1 || { echo 'ares-usbhost requires CART_USB=1'; exit 1; }
	$(MAKE) -f n64/ares/Makefile $(@:ares-%=%) \
	    ARES_IMAGE=$(IDO_IMAGE) EFS=$(EFS_DIR)/irix.efs USB_EFS=$(USB_TEST_EFS) \
	    MULTI_EFS=$(EFS_DIR)/multi-test.efs ARES_MULTI=$(EFS_DIR)/test-accounts/passwords

ares-multi: $(EFS_DIR)/multi-test.efs ido ares-tools
ares-multi: MULTI_ROM = $(IDO_IMAGE)
ares-multi: MULTI_EFS = $(EFS_DIR)/multi-test.efs
ares-sdk-multi: sdk-test-rootfs ares-tools
ares-sdk-multi: MULTI_ROM = $(DEV_IMAGE)
ares-sdk-multi: MULTI_EFS = $(SDK_DIR)/test.efs
ares-multi ares-sdk-multi:
	@test "$(CART_USB)" = 1 || { echo 'ares-multi requires CART_USB=1'; exit 1; }
	@set -e; for video in $(or $(ARES_VIDEO),320x240 640x480); do for depth in $(or $(ARES_DEPTH),16 32); do \
	    $(MAKE) -f n64/ares/Makefile test ARES_MODES=U ARES_MULTI=$(EFS_DIR)/test-accounts/passwords \
	        ARES_VIDEO=$$video ARES_DEPTH=$$depth SUFFIX=-multi-$$video-$$depth ARES_IMAGE=$(MULTI_ROM) \
	        EFS=$(MULTI_EFS) FLASH=$(dir $(MULTI_EFS))cart-multi.bin; \
	done; done

ido-ares-net: ARES_ARGS = $(call local_ares_args,net,-net)
local_ares_inputs = $(if $(ARES_IMAGE),,ido) $(if $(EFS),,ido-$(1)) ares-tools
ido-ares-test: $(call local_ares_inputs,rootfs)
native-ares-test ido-ares-test:
	$(MAKE) -f n64/ares/Makefile test $(ARES_ARGS)
ifeq ($(CART_USB),1)
native-ares-net: ARES_ARGS = EFS=$(OUT)/net.efs
native-ares-net: native-net-rootfs
ido-ares-net: $(call local_ares_inputs,net-rootfs)
native-ares-net ido-ares-net:
	$(MAKE) -f n64/ares/Makefile test ARES_MODES=U ARES_NET=1 ARES_ROUTE=$(or $(ARES_ROUTE),$(if $(EFS),0,1)) $(ARES_ARGS)
ido-ares-io: $(call local_ares_inputs,rootfs)
native-ares-io ido-ares-io:
	@set -e; for io in replay ctrl stuck overlap once persistent ssi; do \
	    $(MAKE) -f n64/ares/Makefile test ARES_MODES=U BOOT_IO=$$io $(ARES_ARGS); \
	done
else
native-ares-net native-ares-io ido-ares-net ido-ares-io:
	@echo "$@ requires a USB-enabled kernel (CART_POLL=0 CART_USB=1)" >&2; exit 1
endif
ares-fetch: | $(OUT)
	$(MAKE) -f n64/ares/Makefile fetch

# HexyCore simulation is independent of the cartridge builds.
include hexy/Makefile

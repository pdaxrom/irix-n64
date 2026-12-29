# Invoke from the project root. All generated kernel files stay in D.
include n64/ido/tools.mk
SHELL := /bin/bash
.DEFAULT_GOAL := kernel
.DELETE_ON_ERROR:
N64_INST ?= $(HOME)/Library/n64-toolchain
M := $(N64_INST)/bin/mips64-elf-
CART_POLL ?= 0
CART_USB ?= $(if $(filter 1,$(CART_POLL)),0,1)
VAR_KB ?= 128
VAR_COMPRESS ?= 0
ZRAM_KB ?= 0
ZRAM_LIMIT_KB ?= 384
IDO_TARGET ?= IP64
LINK_SCRIPT := n64/ido/ip64.ld
ASM_ISA := -mips3
BOARD_INC := n64/ip64
ifeq ($(IDO_TARGET),IP63)
D := out/ip63
PRODUCT := IP63_O32
IMAGE := unix.ip63
PLATFORM := -DIP63 -D_VCE_AVOIDANCE
BOARD_INC := hexy/ip63
LINK_SCRIPT := hexy/ido/ip63.ld
ASM_ISA := -mips2
else ifeq ($(IDO_TARGET),IP20)
D := out/ip20-$(IDO_HEADERS)
PRODUCT := 4D40_O32
IMAGE := unix.min
PLATFORM := -DLIGHT -DIP20 -DJUMP_WAR -DPROBE_WAR -DBADVA_WAR -D_MEM_PARITY_WAR \
    -DSW_FAST_CACHE_SYNCH -DCKPT -DIDLESTACK_FASTINT
LINK_FLAGS := -e start --defsym=ip20_base=0x88004000
LBOOT_PATCH := n64/lboot/ip20.patch
else ifeq ($(IDO_TARGET),IP64)
IDO_DIR ?= out/ido-$(IDO_HEADERS)
D := $(IDO_DIR)
PRODUCT := IP64_O32
IMAGE := unix.n64
PLATFORM := -DIP64 -D_VCE_AVOIDANCE
else
$(error IDO_TARGET must be IP20, IP63 or IP64)
endif
K := $(D)/irix/kern
MASTER := $(D)/sysgen/master.c
include n64/lboot/host.mk
I := $(D)/include
RULES := n64/ido/Makefile n64/ido/tools.mk
PATCHES := n64/common/compat.patch
ifeq ($(IDO_TARGET),IP63)
include hexy/ido/board.mk
else ifeq ($(IDO_TARGET),IP64)
PATCHES += n64/ip64/platform.patch n64/ip64/board.patch
BOARD_HEADER := n64/ip64/IP64.h
else
PATCHES += n64/ido/ip20-asm.patch
endif
PATCHES += n64/ido/asm.patch
ifeq ($(IDO_TARGET),IP63)
PATCHES += $(sort $(wildcard hexy/patches/*.patch))
endif

# Recreate the private source copy whenever the overlay changes. No target
# invokes a compiler or runs a patch in orig/. Header search order mirrors
# the native kernel's -nostdinc, ROOT and /usr/include sequence.
$(D)/.stage: $(PATCHES) $(BOARD_HEADER) $(RULES)
	mkdir -p $(D)/{irix,out,obj,logs} $(I)/{sys/fs,ksys,arcs,procfs,fifofs,pipefs,namefs}
	test -L $(D)/n64 || ln -s ../../n64 $(D)/n64
	cp -Rf orig/irix/kern $(D)/irix/
	chmod -R u+w $(K)
	@set -e; for p in $(PATCHES); do git apply --whitespace=nowarn --directory=$(D) $$p; done
	$(if $(filter IP63,$(IDO_TARGET)),sh hexy/ido/slots.sh $(K))
	$(if $(BOARD_HEADER),cp $(BOARD_HEADER) $(K)/sys/)
	cp -Rf orig/irix/include/rpc orig/eoe/include/arpa $(K)/bsd/{net,netinet,netns} $(I)/
	cp -f $(K)/bsd/{sys,sesmgr}/*.h $(K)/bsd/tcp-param.h $(K)/os/ksync/klstat.h \
	    $(K)/os/numa/{numa_stats,migr_parms,numa_tests}.h $(K)/fs/procfs/procfs.h \
	    $(K)/os/{scheduler,cpr}/*.h $(I)/sys/
	cp -f $(K)/fs/{efs,xfs,nfs,procfs,specfs}/*.h $(I)/sys/fs/
	cp -f $(K)/os/vm/*.h $(I)/ksys/
	cp -f $(K)/sys/arcs/*.h $(I)/arcs/
	@set -e; for fs in procfs fifofs pipefs namefs; do cp -f $(K)/fs/$$fs/*.h $(I)/$$fs/; done
	cd $(D) && ROOT="$$PWD" PRODUCT=$(PRODUCT) BWHEN_REL=6.5 sh irix/kern/master.d/bwhen.sh 6.5
	touch $@

# Evaluate source prerequisites only after the working tree exists.
.PHONY: stage prepare master kernel
stage: $(D)/.stage
prepare: setup stage
ifeq ($(IDO_TARGET),IP64)
	@set -e; echo '$(CART_POLL) $(CART_USB)' >$(D)/mode.new; \
	if ! cmp -s $(D)/mode.new $(D)/mode; then \
	    rm -f $(D)/obj/cart.o; mv $(D)/mode.new $(D)/mode; \
	fi
	@echo '$(VAR_KB) $(VAR_COMPRESS) $(ZRAM_KB) $(ZRAM_LIMIT_KB)' >$(D)/varsize.new; \
	if ! cmp -s $(D)/varsize.new $(D)/varsize; then \
	    rm -f $(D)/obj/vardisk.o $(D)/obj/swapalloc.o; mv $(D)/varsize.new $(D)/varsize; \
	fi
endif
master: prepare
	$(MAKE) -f n64/ido/Makefile $(MASTER)
kernel: prepare
	$(MAKE) -f n64/ido/Makefile $(D)/out/$(IMAGE)

ifeq ($(IDO_TARGET),IP20)
.PHONY: baseline
baseline: kernel
	$(M)strip -o $(D)/out/unix.stripped $(D)/out/unix.min
	$(M)readelf -l $(D)/out/unix.stripped
	$(M)nm -g $(D)/out/unix.min > $(D)/out/symbols
	@! grep -E ' U | (n64_start|n64_cart_irq|iprdstrategy)$$' $(D)/out/symbols
	@set -e; for sym in start main wd93intr dkscopen du_init startrtclock ecc_exception_recovery; do \
	    grep -q " $$sym\$$" $(D)/out/symbols || { echo "Missing $$sym"; exit 1; }; done
endif

DEFS := -D_PAGESZ=4096 -D_KERNEL -DSTATIC=static -D_MP_NETLOCKS -DMP_STREAMS=1 -DSP $(PLATFORM) -DR4000
INC := -nostdinc -I$(K) -I$(D) $(if $(BOARD_HEADER),-I$(BOARD_INC)) -I$(I) -Iorig/irix/include -Iorig/eoe/include -I$(SYSROOT)
CF := $(DEFS) $(INC) -G 8 -common -Wc,-pic0 -non_shared -mips2 -o32 -O2
AF := $(DEFS) $(INC) -G 8 -Wb,-pic0 -non_shared $(ASM_ISA) -32 -O2
COMMON := $(addprefix $(K)/,$(shell cat n64/ido/sources))
ifeq ($(IDO_TARGET),IP63)
COMMON := $(filter-out $(K)/ml/llfast.s $(K)/ml/soft_fp/mul64.s,$(COMMON))
endif
ifeq ($(IDO_TARGET),IP20)
# Match the modules linked into the Indy size baseline. The IP20 uses
# the 8254 timer, Zilog serial, WD93 SCSI and the R4000 parity workarounds.
BOARD := n64/common/sync_o32.s
COMMON := $(filter-out $(K)/ml/timer_r4000.c,$(COMMON))
COMMON += $(addprefix $(K)/,ml/IP20.c ml/IP20asm.s ml/LOCORE/R4Kvce.s ml/LOCORE/ecc_exc.s \
    ml/LOCORE/ecc_vec.s ml/LOCORE/intrfast.s ml/arcs.c ml/cacheops.s ml/delay.c ml/delayasm.s \
    ml/mcparasm.s ml/mcparity.c ml/pio.c ml/timer_8254.c ml/upgraph.c os/proc/pproc_ckpt.c \
    io/dbg.c io/disksub.c io/dksc.c io/scsi.c io/tpscutil.c io/vdma.c io/vme.c io/wd93.c io/zduart.c)
else ifneq ($(IDO_TARGET),IP63)
BOARD := n64/entry.s n64/ip64/romfs.c n64/ip64/flash.c out/usbecm.c n64/ip64/usbn.c \
    n64/early.c n64/ip64/IP64.c n64/ip64/cache.s n64/ip64/cart.c n64/common/sync_o32.s n64/ip64/video.c
BOARD += n64/ip64/bootenv.c out/input/si.c out/input/joybus.c n64/ip64/ai.c
USBH = n64/ip64/usbhost.c n64/ip64/usbnet.c $(addprefix out/usbh/usb/,usb_subr.c usb_task.c usb_core.c uhub.c umass.c umass_bbb.c)
USBH += out/usbh/disk/disk_subr.c out/usbh/fs/fat/fat_subr.c
USBH += n64/ip64/usbhid.c n64/ip64/hidreport.c out/usbh/input/kbdmap.c
$(addprefix $(D)/obj/,usbhid.o hidreport.o joy.o cartuart.o): n64/ip64/include/sys/ip64hid.h
BOARD += $(USBH)
USBH_OBJS := $(addprefix $(D)/obj/,$(notdir $(USBH:.c=.o)) usbdisk.o fat.o)
$(USBH_OBJS): EXTRA = -Iout/usbh
$(USBH_OBJS): out/usbh/.stage
DRIVERS := n64/ip64/cartuart.c n64/ip64/romdisk.c n64/ip64/joy.c n64/ip64/romfsdrv.c n64/ip64/usbdisk.c n64/ip64/fat.c
DRIVERS += n64/ip64/kdsp.c
$(D)/obj/kdsp.o: n64/ip64/kdsp.c n64/ip64/include/sys/hdsp.h n64/ip64/include/dmedia/audio.h
BOARD_EXTRA := out/cartstore.o out/rom_restart.o
$(addprefix $(D)/obj/,si.o joybus.o joy.o cartuart.o): EXTRA = -Iout/input
$(addprefix $(D)/obj/,si.o joybus.o joy.o cartuart.o): out/input/.stage
BOARD += n64/ip64/vardisk.c $(K)/io/ram.c
endif
FILES := $(BOARD) $(subst $(K)/master.c,$(MASTER),$(COMMON)) $(DRIVERS)
obj = $(addprefix $(D)/obj/,$(addsuffix .o,$(basename $(notdir $(1)))))
OBJS := $(call obj,$(FILES))
ifneq ($(words $(sort $(OBJS))),$(words $(FILES)))
$(error Duplicate $(IDO_TARGET) object name)
endif
INPUTS := $(D)/.stage $(SDK)/$(IDO_HEADERS)/.headers $(ICC) $(if $(BOARD_HEADER),$(wildcard $(BOARD_INC)/*.h))
$(D)/obj/priface.o: EXTRA = -D_INTERFACE_NATIVE
$(D)/obj/cart.o: EXTRA = -DIP64_CART_POLL=$(CART_POLL) -DIP64_CART_USB=$(CART_USB)
$(D)/obj/vardisk.o: EXTRA = -DIP64_VAR_KB=$(VAR_KB) -DIP64_VAR_COMPRESS=$(VAR_COMPRESS) -Iout/ramcomp
$(D)/obj/vardisk.o: EXTRA += -DIP64_ZRAM_LIMIT_KB=$(ZRAM_LIMIT_KB)
$(D)/obj/vardisk.o: $(if $(filter-out 0,$(VAR_COMPRESS) $(ZRAM_KB)),out/ramcomp/.stage)
ifeq ($(IDO_TARGET),IP64)
$(D)/obj/vardisk.o $(D)/obj/swapalloc.o: EXTRA += -DIP64_ZRAM_KB=$(ZRAM_KB)
$(D)/obj/vardisk.o $(D)/obj/swapalloc.o: $(D)/varsize
endif
$(D)/obj/video.o: EXTRA = -I$(N64_INST)/mips64-elf/include
$(call obj,$(MASTER)): EXTRA = -DDEFAULTSEMAMETER=1 -DNOPROBE
$(call obj,$(filter $(K)/bsd/%,$(FILES))): EXTRA = -I$(K)/bsd -signed

# The compiler calculates o32 structure offsets. The host decodes those
# offsets after GNU ld has resolved the pointer to each macro name.
$(D)/genassym.o: $(K)/ml/genassym.c $(INPUTS)
	$(ICC) $(CF) -D_GENASSYM -c $< -o $@
$(D)/assym: n64/ido/assym.c
	$(CC) -O2 -Wall -Wextra -Werror $< -o $@
$(D)/rss-layout.o: n64/ares/rss-layout.c $(INPUTS)
	$(ICC) $(CF) -c $< -o $@
$(D)/assym.h: $(D)/genassym.o
$(D)/rss-layout.h: $(D)/rss-layout.o
$(D)/assym.h $(D)/rss-layout.h: n64/ido/assym.ld $(D)/assym
	$(M)ld -EB -m elf32ebmip -T n64/ido/assym.ld -o $(@:.h=.elf) $(filter %.o,$^)
	$(M)objcopy -O binary -j .table $(@:.h=.elf) $(@:.h=.bin)
	$(D)/assym <$(@:.h=.bin) >$@

define object_rules
$(call obj,$1): $1 $(INPUTS) $(if $(filter %.s,$1),$(D)/assym.h)
	@$(ICC) $(if $(filter %.s,$1),$(AF),$(CF)) $$(EXTRA) -c $$< -o $$@ >$(D)/logs/$$(@F) 2>&1 || \
	    { echo "FAILED $$<"; head -20 $(D)/logs/$$(@F); exit 1; }
endef
$(foreach f,$(FILES),$(eval $(call object_rules,$f)))
$(D)/obj/cart.o: $(D)/mode
ifneq ($(IDO_TARGET),IP20)
$(D)/obj/$(IDO_TARGET).o: n64/common/r4k-up.h n64/common/checkpoint.h n64/common/board-names.h
$(D)/obj/entry.o $(D)/obj/diagnostic.o: n64/common/tlb-entry.inc n64/common/board-names.h
$(D)/obj/early.o $(D)/obj/diag-early.o: n64/common/early-console.h n64/common/early-vector.h n64/common/board-names.h
$(D)/obj/cache.o: n64/common/cache-aliases.inc
$(D)/obj/uart.o $(D)/obj/cartuart.o: n64/common/ipcu.h
$(D)/obj/usbhid.o $(D)/obj/hxinput.o: n64/common/tty-key.h
$(D)/obj/romdisk.o $(D)/obj/sd.o: n64/common/raw-root.h n64/ip64/diskio.h
$(D)/obj/vardisk.o: n64/common/vardisk.h n64/common/board-names.h
$(D)/obj/main.o: $(BOARD_INC)/rootcheck.h n64/common/rootcheck.h
ifeq ($(IDO_TARGET),IP64)
$(D)/obj/vardisk.o: n64/ip64/var-extra.h
endif
endif
$(D)/obj/video.o: $(N64_INST)/mips64-elf/include/font.h

include n64/lboot/modules.mk

# IDO omits EF_MIPS_ABI_O32. BFD treats the MIPS III objects as a different
# ABI from MIPS II. Check all inputs before allowing that combination.
ALL_OBJS := $(OBJS) $(call obj,$(EXTRA_SRC))
# A separate master invocation can compile cart.o in the same second as
# the previous link. Track which configuration reached the final ELF.
LINK_CONFIG := $(CONFIG)
ifeq ($(IDO_TARGET),IP64)
LINK_CONFIG += $(CART_POLL) $(CART_USB) $(VAR_KB) $(VAR_COMPRESS) $(ZRAM_KB) $(ZRAM_LIMIT_KB)
endif
ifneq ($(LINK_CONFIG),$(shell cat $(D)/linked 2>/dev/null))
$(D)/out/$(IMAGE): force-sysgen
endif
$(D)/out/$(IMAGE): $(OBJS) $(BOARD_EXTRA) $(LINK_SCRIPT) n64/ido/sources
	@$(M)readelf -h $(ALL_OBJS) >$(D)/headers
	@LC_ALL=C awk -v n=$(words $(ALL_OBJS)) '/Class:.*ELF32/ {c++} /Data:.*big endian/ {d++} \
	    /Machine:.*MIPS/ {m++} /Flags:.*0x[12]000000[01],/ {f++} \
	    END {if (c!=n || d!=n || m!=n || f!=n) {print "Unexpected IDO object ABI"; exit 1}}' $(D)/headers
	@echo "Linking $(words $(link_objects)) $(IDO_TARGET) objects into $@"
	@set -e; tmp=$$(mktemp -d $(D)/stub.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	    $(M)ar crsD "$$tmp/optional.a" $(optional_objects); mv "$$tmp/optional.a" $(D)/optional.a
	@$(M)ld -EB -m elf32ebmip -G 8 $(if $(filter-out IP63,$(IDO_TARGET)),--no-warn-mismatch) $(LINK_FLAGS) -T $(LINK_SCRIPT) \
	    -Map $(D)/kernel.map -o $@ $(link_objects) $(BOARD_EXTRA) $(D)/optional.a
	@printf '%s\n' "$(LINK_CONFIG)" >$(D)/linked

# The IRIX link stages archives even when ld ultimately extracts no members.
# Compile those additional stubs for USE and dependency resolution in lboot.
SCAN_STUBS := cxfsstubs shareIIstubs mgvstubs frustubs xfsrtstubs crimestubs \
    mgrasstubs nlmstubs aclstubs aclnfsstubs xfsdmapistubs bpqueuestubs \
    xfsquotasstubs efsstubs gr2stubs ng1stubs vidstubs pipefsstubs dnstubs cprstubs
EXTRA_SRC := $(addprefix $(K)/stubs/,$(addsuffix .c,$(SCAN_STUBS)))
ifeq ($(IDO_TARGET),IP20)
EXTRA_SRC += $(K)/io/vme/vmestubs.c
endif
$(foreach f,$(EXTRA_SRC),$(eval $(call object_rules,$f)))

# Map IDO translation units to the modules in n64/ip64/targets. Keep the
# directory grouping explicit for the archives that span several subtrees.
src = $(filter $(addprefix $(K)/,$(1)),$(COMMON))
kernel := $(BOARD) $(call src,ml/% btool/% os/prsgi.c)
nolocks := $(call src,ml/cnolocks.c ml/snolocks.s)
kernel := $(filter-out $(nolocks),$(kernel))
single := $(DRIVERS) $(call src,fs/hwgfs/acl_hwg.c io/scsi.c io/tpscutil.c io/dksc.c io/wd93.c)
single += $(call src,$(addprefix io/,$(addsuffix .c,cn mem zero sharena gentty clone ldterm ptem log \
    sad ipc msg sem psema usync klog usema cdl stty_ld pipemod connld)))
ptc := $(K)/io/spty.c
graph := $(call src,io/graph/%)
stream := $(call src,io/streams/%)
sduart := $(call src,io/zduart.c)
io := $(filter-out $(single) $(ptc) $(graph) $(stream) $(sduart),$(call src,io/%))
kmem := $(call src,sgi/kern_heap.c sgi/kmem_zone.c)
sgi := $(filter-out $(kmem),$(call src,sgi/%))
uds := $(call src,bsd/uds/%)
bsd := $(filter-out $(uds),$(call src,bsd/%))
ksync := $(call src,os/ksync/%)
disp := $(call src,os/scheduler/%)
numa := $(call src,os/numa/%)
acl := $(K)/os/acl.c
eag := $(K)/os/eag.c
capability := $(call src,os/capability.c os/cap_able.c)
os := $(filter-out $(kernel) $(ksync) $(disp) $(numa) $(acl) $(eag) $(capability),$(call src,os/%))
fd := $(call src,fs/fdfs/%)
proc := $(call src,fs/procfs/%)
FSTYPES := namefs efs specfs hwgfs fifofs pipefs
$(foreach fs,$(FSTYPES),$(eval $(fs) := $(filter-out $(single),$(call src,fs/$(fs)/%))))
STUBS := $(filter-out aclnfsstubs,$(basename $(notdir $(call src,stubs/%) $(EXTRA_SRC))))
$(foreach stub,$(STUBS),$(eval $(stub) := $(K)/stubs/$(stub).c))
aclstubs += $(K)/stubs/aclnfsstubs.c
ARCHIVES := nolocks ptc graph stream io kmem sgi uds bsd ksync disp numa acl eag capability os \
    fd proc $(FSTYPES) $(STUBS)
ifeq ($(IDO_TARGET),IP20)
vmestubs := $(K)/io/vme/vmestubs.c
ARCHIVES += sduart
endif
archive = $(if $(filter quotastubs,$(1)),quotasstubs,$(1)).a
MODULE_SRC := $(kernel) $(single) $(foreach lib,$(ARCHIVES),$($(lib)))
ifneq ($(sort $(MODULE_SRC)),$(sort $(filter-out $(MASTER),$(FILES)) $(EXTRA_SRC)))
$(error Check module assignments in n64/lboot/modules.mk)
endif
ifneq ($(words $(MODULE_SRC)),$(words $(sort $(MODULE_SRC))))
$(error Duplicate module assignment)
endif

# Assemble a fresh boot directory so removing a driver cannot leave a
# stale object visible to USE. All input objects are big-endian MIPS o32.
MASTER_DIR := $(D)/sysgen
ifeq ($(IDO_TARGET),IP20)
SYSTEM ?= n64/ido/ip20.system
finish_master = grep -q 'wd93edtinit, .*0xbfb00000' "$$work/boot/master.c"
else ifeq ($(IDO_TARGET),IP63)
SYSTEM ?= hexy/ip63/system
MASTER_OVERLAY := hexy/ip63/sd hexy/ip63/uart hexy/ip63/hxio n64/ip64/kdsp
EDT_PATCH := n64/ip64/empty-edt.patch
define finish_master
git apply --whitespace=nowarn --directory="$$work/boot" $(EDT_PATCH); \
	grep -q '^int nedt = 0;' "$$work/boot/master.c"; \
	grep -q 'iprdstrategy' "$$work/boot/master.c"; grep -q 'ipcuinfo' "$$work/boot/master.c"
endef
else
SYSTEM ?= n64/ip64/system
MASTER_OVERLAY := n64/ip64/romdisk n64/ip64/cartuart n64/ip64/joy n64/ip64/romfsdrv n64/ip64/usbdisk n64/ip64/fat
MASTER_OVERLAY += n64/ip64/kdsp
EDT_PATCH := n64/ip64/empty-edt.patch
define finish_master
git apply --whitespace=nowarn --directory="$$work/boot" $(EDT_PATCH); \
	grep -q '^int nedt = 0;' "$$work/boot/master.c"; \
	grep -q 'iprdstrategy' "$$work/boot/master.c"; grep -q 'ipcuinfo' "$$work/boot/master.c"; \
	grep -q 'ipumstrategy' "$$work/boot/master.c"; grep -q 'ipumwrite' "$$work/boot/master.c"; \
	grep -q 'ipfat_vfsops' "$$work/boot/master.c"; \
	grep -q 'ipjbioctl' "$$work/boot/master.c"; \
	grep -q 'kdspmap' "$$work/boot/master.c"; grep -q 'kdsppoll' "$$work/boot/master.c"
endef
endif
MTUNE ?= orig/irix/kern/mtune
STUNE ?= $(MTUNE)/stune
MASTER_D ?= orig/irix/kern/master.d
# Prevent implicit .c -> executable rules for extensionless configuration files.
$(MASTER_OVERLAY) $(wildcard $(MASTER_D)/*) $(wildcard $(MTUNE)/*): ;

# Apple Make can see consecutive configurations in the same second.
# Compare the inputs with the last successful run before checking timestamps.
.PHONY: force-sysgen
SETTINGS := $(MASTER_DIR)/settings
CONFIG := $(MASTER_D) $(MTUNE) $(shell cksum $(SYSTEM) $(STUNE) 2>/dev/null)
ifneq ($(CONFIG),$(shell cat $(SETTINGS) 2>/dev/null))
$(MASTER): force-sysgen
endif

MODULES := $(MASTER_DIR)/modules
define stage_boot
work=$$(mktemp -d $(MASTER_DIR)/build.XXXXXX); \
	trap 'rm -rf "$$work"' EXIT; \
	mkdir "$$work/boot"; cp -R $(MASTER_D) "$$work/master.d"; chmod u+w "$$work/master.d"; \
	$(if $(MASTER_OVERLAY),cp $(MASTER_OVERLAY) "$$work/master.d/";) \
	cp $(call obj,$(single)) "$$work/boot/"; \
	$(M)ld -r -T n64/lboot/kernel.ld -EB -m elf32ebmip -G 8 --no-warn-mismatch -o "$$work/boot/kernel.o" $(call obj,$(kernel)); \
	$(foreach lib,$(ARCHIVES),$(M)ar crsD "$$work/boot/$(call archive,$(lib))" $(call obj,$($(lib)));) \
	ln -s ptc.a "$$work/boot/pts.a"; ln -s bsd.a "$$work/boot/socket.a"
endef

define run_lboot
$(LBOOT) -N -v -l -m "$$work/master.d" -b "$$work/boot" -s $1 \
	    -c $2 -n $(MTUNE)
endef

$(MASTER): $(if $(wildcard $(MODULES)),,force-sysgen)
$(MASTER): $(LBOOT) $(call obj,$(MODULE_SRC)) $(SYSTEM) $(STUNE) $(MTUNE) $(wildcard $(MTUNE)/*) \
    $(MASTER_D) $(wildcard $(MASTER_D)/*) $(MASTER_OVERLAY) $(EDT_PATCH) \
    n64/ido/sources n64/lboot/modules.mk n64/lboot/kernel.ld
	@echo "Generating $@ with native lboot"
	@mkdir -p $(@D)
	@set -e; $(stage_boot); \
	$(call run_lboot,$(SYSTEM),$(STUNE)) > "$$work/log"; \
	$(finish_master); \
	awk '/^kernel[.]o master[.]o / { $$1=$$1; print; n++ } END {exit n!=1}' "$$work/log" > "$$work/modules"; \
	printf '%s\n' "$(CONFIG)" > "$$work/settings"; \
	rm -f $(call obj,$(MASTER)); \
	mv "$$work/modules" $(MODULES); mv "$$work/boot/master.c" $@; mv "$$work/settings" $(SETTINGS)

# Expand only modules selected by lboot. Repeated archives and the two
# aliases select their objects once. Read the list after generating it.
members.kernel.o := $(kernel)
members.master.o := $(MASTER)
$(foreach f,$(single),$(eval members.$(notdir $(call obj,$f)) := $f))
$(foreach lib,$(ARCHIVES),$(eval members.$(call archive,$(lib)) := $($(lib))))
members.pts.a := $(ptc)
members.socket.a := $(bsd)
# Unlike the IRIX linker, GNU ld extracts efsstubs.o for its initialized
# efs_fstype even when real EFS defines that symbol as COMMON. Only offer
# a fallback archive when its implementation is absent.
modules = $(shell cat $(MODULES))
unneeded_stubs = $(addsuffix stubs.a,$(basename $(filter %.a,$(modules))))
selected = $(foreach mod,$(filter-out $(unneeded_stubs),$(modules)),\
    $(if $(members.$(mod)),$(members.$(mod)),$(error Unknown lboot module $(mod))))
link_objects = $(filter $(call obj,$(selected)),$(OBJS))
optional_objects = $(call obj,$(sort $(filter $(EXTRA_SRC),$(selected))))

include n64/lboot/tests.mk

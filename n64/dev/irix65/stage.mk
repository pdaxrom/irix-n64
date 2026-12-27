# The standalone system and the SDK use the same source-built programs.
P65 := n64/dev/irix65
BUILD65 := $(abspath out/dev/irix65)
BIN65 := $(BUILD65)/bin
LIB65 := $(BUILD65)/lib
CMD65 := $(CURDIR)/orig/eoe/cmd
INIT_FILES += $(P65)/inittab
image: $(P65)/disk/mkfs $(P65)/disk/fsck
TOOLS += fdisk gpt fstyp mkfs.fat fsck.fat mkfs_efs fsck_efs efscopy sgikopt mixer
SHARED_TOOLS :=
REPLACED_TOOLS := df du vt100 xterm ansi dumb
LIBDIRS := lib
ifeq ($(SYSTEM_ONLY),1)
IMAGE := $(SYSTEM65_DIR)
GEOMETRY := 32768 512 1 32 511 1 1
else
ifneq ($(WITH_N64),1)
$(error Choose make rootfs65 or make sdk-rootfs65)
endif
include $(P65)/headers.mk

# IDO 7.1 ships ELF-aware o32 object tools under usr/lib/coff.
# Keep both the driver's private paths and the public command names.
PASS := $(filter-out driverwrap ld $(OBJTOOLS),$(PASS)) $(addprefix coff/,$(OBJTOOLS))
define install_drivers
$(if $(filter 1,$(FULL_USB)),cp $(BIN65)/cxxld usr/lib/ld,ln -s uld usr/lib/ld); \
for tool in $(OBJTOOLS); do ln -s coff/$$tool usr/lib/$$tool; done; \
for tool in cc as ld $(OBJTOOLS); do ln -s ../lib/$$tool usr/bin/$$tool; done;
endef

# All operating system files come from the source build.
BASE_FILES :=
DEV_FILES := $(filter-out %/compiler_eoe.sw32 %/dev.idb %/dev.sw,$(DEV_FILES))

# Use the same include order as the IP64 commands. Where the public install
# path differs from the kernel layout, install the file at its public name.
define install_headers65
mkdir -p $(addprefix usr/include/,$(sort $(dir $(HEADERS)))) usr/include/machine usr/include/msgs usr/include/procfs; \
for h in $(filter-out curses.h term.h unctrl.h,$(HEADERS)); do \
    for dir in $(CURDIR)/orig/irix/kern/bsd $(CURDIR)/orig/irix/kern $(CURDIR)/orig/eoe/include $(CURDIR)/out/irix-gcc/65/usr/include; do \
        if test -f "$$dir/$$h"; then break; fi; \
    done; \
    cp "$$dir/$$h" "usr/include/$$h"; \
done; \
cp $(BUILD65)/obj/screen/curses.h $(BUILD65)/obj/screen/term.h $(CURDIR)/orig/eoe/lib/libcurses/screen/src/unctrl.h usr/include/; \
cp $(CURDIR)/orig/irix/kern/os/vm/pcache.h $(CURDIR)/orig/irix/kern/os/vm/vnode_pcache.h usr/include/ksys/; \
cp $(CURDIR)/orig/irix/kern/fs/procfs/procfs.h usr/include/sys/; \
ln -s ../sys/procfs.h usr/include/procfs/procfs.h; \
cp $(BUILD65)/ip64-user/hinv-src/sys/sbd.h usr/include/sys/; \
cp $(CURDIR)/n64/ip64/cart.h $(CURDIR)/n64/ip64/ip64invent.h usr/include/; \
mkdir -p usr/include/dmedia; \
cp $(CURDIR)/n64/ip64/include/audio.h usr/include/; \
cp $(CURDIR)/n64/ip64/include/dmedia/audio.h usr/include/dmedia/; \
cp $(CURDIR)/n64/ip64/include/sys/hdsp.h $(CURDIR)/n64/ip64/include/sys/ip64hid.h usr/include/sys/; \
cp $(CURDIR)/out/input/machine/joybus.h usr/include/machine/; \
cp $(BUILD65)/include/msgs/uxsgicore.h usr/include/msgs/;
endef

define install_dev65
load os/ultra dev usr/include/make/PRdefs; \
cp $(BIN65)/showprods usr/sbin/; \
cp $(addprefix $(BUILD65)/crt/,crt1.o crtn.o) usr/lib/; \
mkdir -p usr/lib/coff; \
cp $(addprefix $(CURDIR)/$(P65)/,inspect.c checkmath.c checkcis.s checkmath altone.c) sdk/; \
$(install_headers65)
endef
endif

ifeq ($(AUDIO_TEST),1)
include $(P65)/audio.mk
define install_audio
cp $(abspath $(AL_BIN)) sbin/;
endef
endif

MAKERULES65 := $(CURDIR)/orig/eoe/include/makerules
RULES65 := $(filter-out %/releasedefs,$(wildcard $(MAKERULES65)/*defs $(MAKERULES65)/*rules))
define install_base
mkdir -p usr/include/make; \
cp $(BIN65)/pmake usr/sbin/; ln -s pmake usr/sbin/smake; \
cp $(RULES65) $(BUILD65)/rules/releasedefs $(CMD65)/pmake/lib/mk/*.mk usr/include/make/; \
$(install_dev65) \
$(install_audio) \
cp $(LIB65)/libc.so.1 $(LIB65)/libdisk.so $(BUILD65)/rld/rld lib/; \
cp $(LIB65)/libm.so usr/lib/; \
cp $(LIB65)/libaudio.so usr/lib/libaudio.so.1; \
ln -s libaudio.so.1 usr/lib/libaudio.so; \
ln -s ../../lib/libdisk.so usr/lib/libdisk.so; \
ln -s ../../lib/iaf usr/lib/iaf; \
cp $(CMD65)/bsd/protocols $(CURDIR)/$(P65)/ioctl.syscon etc/; \
cp $(addprefix $(BIN65)/,$(filter-out $(CMD_SBIN),$(TOOLS))) sbin/; \
cp $(CURDIR)/$(P65)/disk/mkfs $(CURDIR)/$(P65)/disk/fsck sbin/; \
chmod 755 sbin/mkfs sbin/fsck; \
cp $(BIN65)/ifconfig $(BIN65)/ping usr/etc/;
endef

# The multiuser prototype takes these entries from the staging directory.
define stage_commands
mkdir "$$tmp/cmd"; \
cp $(addprefix $(BIN65)/,df du) $(addprefix $(BUILD65)/terminfo/,ansi dumb vt100 xterm) "$$tmp/"; \
cp $(addprefix $(BIN65)/,ftpd gzip $(filter-out ln clear which dirname true false,$(CMD_SBIN) $(CMD_BIN) $(CMD_BSD))) "$$tmp/cmd/"; \
cp $(BIN65)/mv "$$tmp/cmd/ln"; \
cp $(addprefix $(LIB65)/,libmalloc.so $(CMD_LIB)) "$$tmp/cmd/"; \
for p in bsd/clear bsd/which dirname/dirname true/true false/false; do cp "$(CMD65)/$$p.sh" "$$tmp/cmd/$${p##*/}"; done;
endef

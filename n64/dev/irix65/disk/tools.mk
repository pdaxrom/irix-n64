# Native o32 disk administration for the source-built IRIX images.
DISKSRC := $(P)/disk
DISKOBJ := $(B)/disk
FATSRC := $(IP64_SYS_SRC)/fs/fat
SGIEFS := $(C)/efs
DISK_PATCH := $(DISKSRC)/tools.patch
DISK_INPUT := $(addprefix $(IP64_CMD_SRC)/,fdisk/fdisk.c fdisk/fdisk.h fdisk/fdisk_mbr.c \
    gpt/gpt.c mkfs.fat/main.c fsck.fat/main.c) $(FATSRC)/fat.h $(FATSRC)/fat_subr.c \
    $(SGIEFS)/mkfs/mkfs.c $(SGIEFS)/fsck/fsck.c
DISK_FLAGS := -common -DEFS -I$(DISKSRC) -In64/ip64 -I$(DISKOBJ) -I$(SGIEFS)/lib -I$(SGIEFS)/fsck

.PHONY: disk-sources
disk-sources: $(DISKOBJ)/.source
$(DISKOBJ)/.source: $(DISK_INPUT) $(DISK_PATCH) $(DISKSRC)/tools.mk
	mkdir -p $(@D)/fs/fat
	install -m 644 $(IP64_CMD_SRC)/fdisk/fdisk.h $(IP64_CMD_SRC)/fdisk/fdisk.c $(IP64_CMD_SRC)/fdisk/fdisk_mbr.c $(IP64_CMD_SRC)/gpt/gpt.c $(FATSRC)/fat_subr.c $(@D)
	install -m 644 $(FATSRC)/fat.h $(@D)/fs/fat/
	install -m 644 $(IP64_CMD_SRC)/mkfs.fat/main.c $(@D)/mkfs.fat.c
	install -m 644 $(IP64_CMD_SRC)/fsck.fat/main.c $(@D)/fsck.fat.c
	install -m 644 $(SGIEFS)/mkfs/mkfs.c $(@D)/mkfs_efs.c
	install -m 644 $(SGIEFS)/fsck/fsck.c $(@D)/fsck_efs.c
	git apply --whitespace=error --directory=$(@D) $(DISK_PATCH)
	touch $@

DISK_LOCAL := media fstyp
DISK_PORT := gpt fdisk fdisk_mbr mkfs.fat fsck.fat fat_subr mkfs_efs fsck_efs
DISK_OBJECTS := $(addprefix $(DISKOBJ)/,$(addsuffix .o,$(DISK_LOCAL) $(DISK_PORT)))
$(DISK_OBJECTS): $(DISKOBJ)/.source $(DISKSRC)/media.h n64/ip64/diskio.h \
        $(SGIEFS)/fsck/fsck.h $(SGIEFS)/lib/efs.h | setup
$(addprefix $(DISKOBJ)/,$(addsuffix .o,$(DISK_LOCAL))): $(DISKOBJ)/%.o: $(DISKSRC)/%.c
	$(ICC) $(ICCFLAGS) $(DISK_FLAGS) -c $(DISKSRC)/$*.c -o $@
$(addprefix $(DISKOBJ)/,$(addsuffix .o,$(DISK_PORT))):
	$(ICC) $(ICCFLAGS) $(DISK_FLAGS) -c $(@:.o=.c) -o $@

EFS_MK := aino bget bmap cksum enter extend iget iput mklost mknod write
MK_OBJS := $(addprefix $(B)/efs/lib/efs_,$(addsuffix .o,$(EFS_MK)))
CK_OBJS := $(addprefix $(B)/efs/fsck/,dir.o phase1.o phase2.o phase3.o phase4.o phase5.o phase6.o sblk.o)
$(MK_OBJS) $(CK_OBJS): EXTRA := $(DISK_FLAGS)
$(MK_OBJS) $(CK_OBJS): $(SGIEFS)/fsck/fsck.h $(SGIEFS)/lib/efs.h $(DISKSRC)/tools.mk
$(DISKOBJ)/bigio.o: $(L)/libdisk/src/bigio.c | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@

DISK_TOOLS := fdisk gpt fstyp mkfs.fat fsck.fat mkfs_efs fsck_efs efscopy
PROGRAMS += $(DISK_TOOLS) sgikopt
$(T)/sgikopt: $(B)/nvram/nvram.o
$(foreach f,$(DISK_TOOLS),$(eval $(T)/$(f): $(DISKOBJ)/$(f).o $(DISKOBJ)/media.o))
$(T)/fdisk: $(DISKOBJ)/fdisk_mbr.o
$(T)/fstyp $(T)/fsck.fat: $(DISKOBJ)/fat_subr.o
$(T)/mkfs_efs: $(MK_OBJS) $(DISKOBJ)/bigio.o
$(T)/fsck_efs: $(CK_OBJS) $(DISKOBJ)/bigio.o
$(DISKOBJ)/efscopy.c: $(SGIEFS)/ntools/efscopy.c $(DISKSRC)/efscopy.patch
	@mkdir -p $(@D)
	install -m 644 $< $@
	git apply --whitespace=error --directory=$(@D) $(DISKSRC)/efscopy.patch
$(DISKOBJ)/efscopy.o: $(DISKOBJ)/efscopy.c
$(DISKOBJ)/copyio.o: $(DISKSRC)/copyio.c
$(DISKOBJ)/efscopy.o $(DISKOBJ)/copyio.o: $(DISKSRC)/copyio.h $(DISKSRC)/media.h \
        $(SGIEFS)/nlib/libefs.h n64/ip64/diskio.h | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) $(DISK_FLAGS) -DIP64_COPY -I$(SGIEFS)/nlib -c $(filter %.c,$^) -o $@
$(T)/efscopy: $(DISKOBJ)/copyio.o $(B)/efs/nlib/efs_mount.o $(B)/efs/nlib/efs_iget.o
.PHONY: disks
disks: $(addprefix $(T)/,$(DISK_TOOLS) sgikopt)
all: disks

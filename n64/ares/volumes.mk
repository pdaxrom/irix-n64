# Disposable file-backed inputs for a virtual flash drive. Both tables use
# the same four volumes, including the existing SGI mkfs_efs probe.
REBSD ?= $(HOME)/Work/N64/retrobsd
RBC = $(REBSD)/src/cmd
VOL = $(B)/volumes
PROBE_EFS ?= out/macos-efs/probe.efs
EFSCAT ?= out/macos-efs/efscat

$(VOL):
	mkdir -p $@
$(VOL)/gpt: $(RBC)/gpt/gpt.c | $(VOL)
	$(CC) -std=c99 -DGPT_HOST $< -o $@
$(VOL)/mkfs.fat: $(RBC)/mkfs.fat/main.c | $(VOL)
	$(CC) -std=c99 -DMKFS_FAT_HOST $< -o $@
$(VOL)/fsck.fat: $(RBC)/fsck.fat/main.c $(REBSD)/sys/fs/fat/fat_subr.c | $(VOL)
	$(CC) -std=c99 -I$(REBSD)/sys $^ -o $@
$(VOL)/mbr: n64/ares/mbr.c n64/ares/volumes.h $(RBC)/fdisk/fdisk_mbr.c $(RBC)/fdisk/fdisk.h | $(VOL)
	$(CC) -std=c99 -I$(RBC)/fdisk $(filter %.c,$^) -o $@
$(VOL)/fat16 $(VOL)/fat32: $(VOL)/mkfs.fat
	dd if=/dev/zero of=$@ bs=1048576 count=$(if $(filter %16,$@),4,36) 2>/dev/null
	$< -F $(@:$(VOL)/fat%=%) -n IRIX $@
$(VOL)/mbr.img: $(VOL)/mbr $(VOL)/fat32 $(PROBE_EFS) $(VOL)/fat16
	$^ >$@
$(VOL)/gpt.img: $(VOL)/mbr.img $(VOL)/gpt
	cp $< $@
	$(VOL)/gpt -m $@
$(VOL)/gptbackup.img: $(VOL)/gpt.img
	cp $< $@
	printf 'BROKEN!!' | dd of=$@ bs=512 seek=1 conv=notrunc 2>/dev/null

VOLUME_RUNS = usbh-mbr usbh-gpt usbh-gptbackup
FSINFO_RUNS = $(addprefix usbh-fsinfo-,hint count backup dirty)
.PHONY: volumes $(VOLUME_RUNS) $(FSINFO_RUNS)
volumes: $(VOLUME_RUNS) $(FSINFO_RUNS)
$(VOLUME_RUNS): usbh-%: $(VOL)/%.img
$(FSINFO_RUNS): $(VOL)/gpt.img
$(VOLUME_RUNS) $(FSINFO_RUNS): usbh-%: $(VOL)/fsck.fat $(B)/ip64 $(ROM).z64 $(B)/$(ARES_IMAGE)-host-umass.bin
	@set -eu; dir=$(VOL)/$(ARES_IMAGE)-$*; mkdir -p $$dir; \
	log=$(B)/$(ARES_IMAGE)-$@; \
	IP64_USBMODE=host IP64_STICK=$* IP64_VOLUME_IMAGE=$(filter %.img,$^) IP64_VOLUME_OUTPUT=$$dir \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $(B)/$(ARES_IMAGE)-host-umass.bin U $(PI_CYCLES) \
	    >$$log.log 2>$$log.trace || { tail -18 $$log.log; tail -10 $$log.trace; exit 1; }; \
	case $* in mbr) table=MBR;; gpt|fsinfo-*) table=GPT;; gptbackup) table=GPT-backup;; esac; \
	test "$$(grep -c "^umass: usb0p[1-4] $$table " $$log.log)" = 8; \
	grep -q '^VOLUMES-PASS' $$log.log; \
	test "$$(grep -c '^FAT32 mount ' $$log.trace)" = 2; \
	grep -q '^ipfat: FAT16 .* (scan)' $$log.log; \
	test "$$(grep -c '^VFAT /fat.* long names OK' $$log.log)" = 4; \
	test "$$(grep -c '^VFAT /fat.* uid=100 moves OK' $$log.log)" = 4; \
	grep -q '^VFAT group and mask OK' $$log.log; \
	if test "$*" = mbr; then grep -Eq '^umass swap reads=[1-9][0-9]* writes=[1-9]' $$log.trace; fi; \
	$(VOL)/fsck.fat -n $$dir/fat16; $(VOL)/fsck.fat -n $$dir/fat32; \
	$(EFSCAT) $$dir/efs /irix.txt | grep -qx IP64-USB; \
	echo "PASS ares $* FAT16 FAT32 EFS swap and USB hub replug"

.PHONY: usbh-shell usbh-admin
usbh-admin: $(VOL)/mbr.img $(VOL)/gpt $(VOL)/fsck.fat $(B)/ip64 $(ROM).z64 $(B)/$(ARES_IMAGE)-host-multi.bin
	@set -eu; dir=$(VOL)/$(ARES_IMAGE)-admin; mkdir -p $$dir; \
	log=$(B)/$(ARES_IMAGE)-$@; \
	$(LOGIN_ENV) IP64_INITSTATE=2 IP64_USBMODE=host IP64_STICK=admin \
	    IP64_VOLUME_IMAGE=$< IP64_VOLUME_OUTPUT=$$dir \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $(B)/$(ARES_IMAGE)-host-multi.bin U $(PI_CYCLES) \
	    >$$log.log 2>$$log.trace || { tail -14 $$log.log; tail -4 $$log.trace; exit 1; }; \
	for line in fat16 fat32 efs PROTECTIVE-MBR MOUNT-BUSY SWAP-BUSY FSINFO-REPAIRED EFS-CHECKED FAT-CHECKED ARES-DONE; do grep -q "^$$line" $$log.log; done; \
	grep -q 'sectors, usable .*primary GPT' $$log.log; \
	if test "$${IP64_LARGE_GPT:-0}" != 1; then \
	    $(VOL)/gpt -p $$dir/disk.img >$$dir/gpt.txt; grep -q 'DATA' $$dir/gpt.txt; \
	fi; \
	$(VOL)/fsck.fat -n $$dir/fat16; $(VOL)/fsck.fat -n $$dir/fat32; \
	$(EFSCAT) $$dir/efs /test | grep -qx IP64; \
	echo "PASS ares fdisk MBR, GPT, mkfs, fstyp, fsck and busy partitions"

usbh-shell: $(VOL)/gpt.img $(VOL)/fsck.fat $(B)/ip64 $(ROM).z64 $(B)/$(ARES_IMAGE)-host-multi.bin
	@set -eu; dir=$(VOL)/$(ARES_IMAGE)-shell; mkdir -p $$dir; \
	log=$(B)/$(ARES_IMAGE)-$@; \
	$(LOGIN_ENV) IP64_INITSTATE=2 IP64_USBMODE=host IP64_STICK=shell \
	    $(if $(filter 1,$(IRIX65)),,IP64_LEGACY_TOOLS=1) \
	    IP64_VOLUME_IMAGE=$< IP64_VOLUME_OUTPUT=$$dir \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $(B)/$(ARES_IMAGE)-host-multi.bin U $(PI_CYCLES) \
	    >$$log.log 2>$$log.trace || { tail -14 $$log.log; tail -4 $$log.trace; exit 1; }; \
	for line in user FAT-CP-OK FAT-MASK-OK IRIX16 IRIX32 IP64-USB ARES-DONE; do grep -q "^$$line" $$log.log; done; \
	test "$$(grep -c '^Bus 001 Device 001: ID 1111:2222 Hub' $$log.log)" = 3; \
	test "$$(grep -c '^Bus 001 Device 002: ID 1234:abcd Mass Storage' $$log.log)" = 2; \
	grep -q '^    Port 3: Device 002, Mass Storage, 12M' $$log.log; \
	test "$$(grep -c '^USB bus 1 device 2: 1234:abcd Mass Storage, 12M, hub 1 port 3' $$log.log)" = 2; \
	if grep -F 'Cannot change target mode' $$log.log; then exit 1; fi; \
	grep -q '^-rwxr-x--- .* /var/new' $$log.log; \
	grep -q '^-rw------- .* /var/existing' $$log.log; \
	grep -q '^-rwxr-x--x .* /var/copy' $$log.log; \
	grep -q '^dr-xr-xr-x .* /var/dircopy' $$log.log; \
	grep -q '^drwx------ .*user .* /var/b/upload' $$log.log; \
	$(VOL)/fsck.fat -n $$dir/fat16; $(VOL)/fsck.fat -n $$dir/fat32; \
	$(EFSCAT) $$dir/efs /irix.txt | grep -qx IP64-USB; \
	echo "PASS ares SDK shell FAT copies, EFS modes, swap and USB replug"

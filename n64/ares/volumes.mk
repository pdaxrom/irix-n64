# Disposable file-backed inputs for a virtual flash drive. Both tables use
# the same four volumes, including the existing SGI mkfs_efs probe.
VOL = $(B)/volumes
PROBE_EFS ?= out/macos-efs/probe.efs
EFSCAT ?= out/macos-efs/efscat

$(VOL):
	mkdir -p $@
$(VOL)/gpt: $(IP64_CMD_SRC)/gpt/gpt.c | $(VOL)
	$(CC) -std=gnu99 -DGPT_HOST $< -o $@
$(VOL)/mkfs.fat: $(IP64_CMD_SRC)/mkfs.fat/main.c | $(VOL)
	$(CC) -std=gnu99 -DMKFS_FAT_HOST $< -o $@
$(VOL)/fsck.fat: $(IP64_CMD_SRC)/fsck.fat/main.c $(IP64_SYS_SRC)/fs/fat/fat_subr.c $(IP64_SYS_SRC)/fs/fat/fat.h | $(VOL)
	$(CC) -std=gnu99 -I$(IP64_SYS_SRC) $(filter %.c,$^) -o $@
$(VOL)/mbr: n64/ares/mbr.c n64/ares/volumes.h $(IP64_CMD_SRC)/fdisk/fdisk_mbr.c $(IP64_CMD_SRC)/fdisk/fdisk.h | $(VOL)
	$(CC) -std=c99 -I$(IP64_CMD_SRC)/fdisk $(filter %.c,$^) -o $@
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

# The only disk here is a private regular file. Start with an empty GPT
# partition, let the guest format it, and boot the result with empty NOR.
.PHONY: usbroot
usbroot: $(VOL)/gpt $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS) $(EFSCAT)
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(VOL)/usbroot.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	disk=$$tmp/disk.img; raw=$$tmp/root.efs; device=/hw/disk/usb0p2; \
	dd if=/dev/zero of=$$disk bs=1048576 count=0 seek=514 2>/dev/null; \
	$(VOL)/gpt -c $$disk && $(VOL)/gpt -a -b 2048 -s 1048576 -l EFS $$disk 2; \
	$(B)/pack $(EFS) $$tmp/cart.bin; $(B)/pack --empty $$tmp/empty.bin; \
	export $(LOGIN_ENV) IP64_INITSTATE=2 IP64_USBMODE=host IP64_VOLUME_OUTPUT=$$tmp IP64_VOLUME_IMAGE=$$disk; \
	unset IP64_ROOT IP64_ROOTRW IP64_ROOTDELAY IP64_ROOTWAIT; \
	run_usb_root() { \
	    log=$(B)/$(ARES_IMAGE)-$$1; echo "ares USB $$1"; \
	    IP64_STICK=$$1 $(B)/ip64 "$(PIF)" $(ROM).z64 $$tmp/$$2.bin U $(PI_CYCLES) \
	      >$$log.log 2>$$log.trace || { tail -20 $$log.log; tail -6 $$log.trace; exit 1; }; \
	    if test "$$2" = empty; then \
	        grep -q "^IP64 root on $$device" $$log.log; grep -q '^IRIS console login: root' $$log.log; \
	        grep -q '^/hw/disk/root .*efs ' $$log.log; \
	    fi; \
	}; \
	run_usb_root root-copy cart; \
	for line in DRY-RUN-OK COPY-OK NONEMPTY-REJECTED FSCK-OK 'IP64 halted'; do grep -q "^$$line" $$log.log; done; \
	grep -q '^efscopy: destination is not empty' $$log.log; \
	$(EFSCAT) --compare $(EFS) $$raw; $(EFSCAT) --space $$raw; \
	dd if=$$raw of=$$disk bs=1048576 seek=1 conv=notrunc 2>/dev/null; \
	$(EFSCAT) --dirty-super $$raw >$$tmp/dirty; \
	dd if=$$tmp/dirty of=$$disk bs=512 seek=2049 conv=notrunc 2>/dev/null; \
	export IP64_ROOT=$$device; \
	export IP64_ROOTDELAY=1 IP64_ROOTWAIT=2; run_usb_root empty cart; \
	grep -q '^IP64 root delay 1 seconds' $$log.log; grep -q '(rootwait=2)' $$log.log; \
	grep -q "^IP64 USB root unavailable: $$device" $$log.log; \
	export IP64_ROOTDELAY=2 IP64_ROOTWAIT=0; run_usb_root root-ro empty; \
	grep -q '^IP64 root delay 2 seconds' $$log.log; grep -q '(rootwait=0)' $$log.log; \
	grep -q '^EFS root mounted read-only' $$log.log; \
	grep -q 'FREE BLK COUNT WRONG' $$log.log; \
	if grep -q '^EFS root mounted read-write' $$log.log; then exit 1; fi; \
	unset IP64_ROOTDELAY IP64_ROOTWAIT; \
	run_usb_root root-fail empty; \
	grep -q '^Root check failed' $$log.log; \
	if grep -q '^EFS root mounted read-write' $$log.log; then exit 1; fi; \
	run_usb_root root-rw empty; \
	grep -q '(rootwait=15)' $$log.log; \
	grep -q '^EFS root mounted read-only' $$log.log; \
	grep -q 'fsck: checking /hw/rdisk/root' $$log.log; \
	grep -q '^EFS root mounted read-write' $$log.log; grep -q '^CC-OK' $$log.log; \
	$(EFSCAT) $$raw /usb-proof | grep -qx USB-PERSISTED; \
	dd if=$$raw of=$$disk bs=1048576 seek=1 conv=notrunc 2>/dev/null; \
	export IP64_ROOTRW=0 IP64_ROOTWAIT=; run_usb_root root-verify empty; \
	grep -q '^IP64 SRAM rootrw=0' $$log.log; \
	grep -q '^USB-PERSISTED' $$log.log; grep -q 'rootwait=forever' $$log.log; \
	grep -q 'Filesystem is clean' $$log.log; grep -q 'Phase 5 - Check Free List' $$log.log; \
	if grep -q 'FREE BLK COUNT WRONG' $$log.log; then exit 1; fi; \
	echo "PASS ares efscopy, 512 MiB USB EFS, rootwait, read-only fsck, repair, remount, IDO and persistence"

# The large filesystem is a partition image. It never goes through ROMFS.
.PHONY: usb-full
usb-full: $(VOL)/gpt $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS) $(EFSCAT)
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(VOL)/full.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	disk=$$tmp/disk.img; log=$(B)/$(ARES_IMAGE)-root-full; \
	test "$$(wc -c <$(EFS))" -eq 1073741824; \
	dd if=/dev/zero of=$$disk bs=1048576 count=0 seek=1090 2>/dev/null; \
	$(VOL)/gpt -c $$disk && $(VOL)/gpt -a -b 2048 -s 2097152 -l EFS $$disk 2; \
	$(VOL)/gpt -a -b 2099200 -s 131072 -t 0657fd6d-a4ab-43c4-84e5-0933c84b4f4f -l SWAP $$disk 3; \
	dd if=$(EFS) of=$$disk bs=1048576 seek=1 conv=notrunc 2>/dev/null; \
	$(B)/pack --empty $$tmp/empty.bin; \
	$(LOGIN_ENV) IP64_INITSTATE=2 IP64_USBMODE=host IP64_STICK=root-full \
	    IP64_ROOT=/hw/disk/usb0p2 IP64_ROOTRW=1 IP64_VOLUME_OUTPUT=$$tmp IP64_VOLUME_IMAGE=$$disk \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $$tmp/empty.bin U $(PI_CYCLES) \
	    >$$log.log 2>$$log.trace || { tail -22 $$log.log; tail -5 $$log.trace; exit 1; }; \
	for line in 'IP64 root on /hw/disk/usb0p2' 'EFS root mounted read-only' 'EFS root mounted read-write' KIT-OK \
	    SMAKE-OK AUTOFILL-OK CHECK-OK NIFF-OK BAD-OK NVF-OK ANIM-OK MAN-OK IDO-MAN-OK INST-MAN-OK TROFF-OK \
	    PREVIEW-OK INST-OK REINSTALL-OK CC-OK ROM-OK SWAP-OK CXX-OK CPTEST-OK FLT-OK \
	    '16 8 4' IMAGE-OK UNSWAP-OK 'IP64 halted'; do \
	    grep -q "^$$line" $$log.log || { tail -30 $$log.log; exit 1; }; \
	done; \
	grep -q -- '-DDEBUG .* -mips2 -o32 .* -c fill.c' $$log.log; \
	grep -q -- '-D_FINALROM .* -mips2 -o32 .* -c fill.c' $$log.log; \
	grep -q -- '-lultra_d' $$log.log && grep -q -- '-lultra_rom' $$log.log || exit 1; \
	nvf=/usr/local/n64kit/niff/nvfview; \
	$(EFSCAT) $(EFS) $$nvf/scene.nvf >$$tmp/scene; \
	size=$$(wc -c <$$tmp/scene); size=$$((size)); \
	for item in 'viewer msn/load/cube 0' 'animal mgk/chars/animal 1'; do \
	    set -- $$item; \
	    $(EFSCAT) $$tmp/root.efs /$$1.bin >$$tmp/viewer; \
	    $(EFSCAT) $(EFS) $$nvf/libexample/$$2.nvf >$$tmp/model; \
	    printf 'NVFV\000\000\000\002' | cmp -n 8 - $$tmp/viewer; \
	    dd if=$$tmp/viewer bs=1 skip=40 count=$$size 2>/dev/null | cmp - $$tmp/scene; \
	    dd if=$$tmp/viewer bs=1 skip=$$((72+size+32*$$3)) 2>/dev/null | cmp - $$tmp/model; \
	done; \
	dd if=$$tmp/viewer bs=1 skip=$$((72+size)) count=8 2>/dev/null >$$tmp/frames; \
	printf '\000\000\000\000Bp\000\000' | cmp - $$tmp/frames; \
	mkdir -p $$tmp/usr/relnotes/c_dev; \
	(cd $$tmp && $(abspath out/dev/inst) $(abspath out/dev/media/ido71)/c_dev.idb \
	    $(abspath out/dev/media/ido71)/c_dev.man usr/relnotes/c_dev/TC); \
	$(EFSCAT) $$tmp/root.efs /usr/relnotes/c_dev/TC | cmp - $$tmp/usr/relnotes/c_dev/TC; \
	echo "PASS ares USB full EFS, SDK, Kit, manuals and SGI package installation"

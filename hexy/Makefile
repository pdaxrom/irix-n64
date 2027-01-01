IP63_MAKE = $(MAKE) -f n64/ido/Makefile IDO_TARGET=IP63
.PHONY: ip63-stage ip63-master ip63-kernel
ip63-master ip63-kernel: ip63-stage
# A cold parallel build must prepare the shared IDO compiler only once.
ip63-kernel ip63-userland: ido-setup
ip63-stage ip63-master ip63-kernel:
	$(IP63_MAKE) $(patsubst ip63-%,%,$@)

.PHONY: ip63-early
ip63-early: ip63-stage
	$(IP63_MAKE) out/ip63/out/early.elf

.PHONY: ip63-rootfs ip63
ip63: ip63-rootfs
ip63-rootfs: ip63-kernel ip63-userland mkfs_efs
	$(N64_INST)/bin/mips64-elf-strip -o out/ip63/out/unix.sd out/ip63/out/unix.ip63
	$(N64_INST)/bin/mips64-elf-objcopy -O binary out/ip63/out/unix.sd out/ip63/unix.bin
	@set -e; tmp=$$(mktemp -d out/ip63/efs.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	 SOURCE_DATE_EPOCH=946684800 $(MKFS_EFS) -q "$$tmp/root" 32768 512 1 32 511 1 1 hexy/efs/root.proto; \
	 $(EFSCAT) "$$tmp/root" /unix | cmp - out/ip63/out/unix.sd; \
	 mv "$$tmp/root" out/ip63/root.efs

PMAX ?= ../pmax
BIOS ?= $(PMAX)/build/bios/HEXYBE.BIN
IP63_AUDIT = python3 hexy/tests/audit.py --pmax "$(PMAX)" --nm "$(N64_INST)/bin/mips64-elf-nm"
.PHONY: ip63-audit ip63-baseline
ip63-audit: ip63-kernel
	$(IP63_AUDIT) --report out/ip63/isa.tsv --map out/ip63/kernel.map out/ip63/out/unix.ip63
ip63-baseline:
	@mkdir -p out/ip63
	$(IP63_AUDIT) --report out/ip63/ip64.tsv --baseline --map out/ido-65/kernel.map out/ido-65/out/unix.n64 >out/ip63/baseline.tsv

IP63_TOOL = $(N64_INST)/bin/mips64-elf-
out/ip63/o32: hexy/tests/o32.S hexy/tests/o32.ld hexy/Makefile | ip63-userland
	@mkdir -p $(@D)
	$(IP63_TOOL)gcc -EB -G0 -mips2 -mfp32 -mabi=32 -mno-abicalls -fno-pic \
	    -nostdlib -static -Iout/irix-gcc/65/usr/include -Wl,-T,hexy/tests/o32.ld -o $@ $<

.PHONY: ip63-host-test ip63-userland ip63-early-efs ip63-user-efs ip63-debug
ip63-host-test: out/ip63/arith-test out/ip63/spi-byte-test out/ip63/sd-dma-test out/ip63/efs-write-test out/ip63/kdsp-test out/ip63/kbd-test
	out/ip63/arith-test
	out/ip63/spi-byte-test
	out/ip63/sd-dma-test
	out/ip63/efs-write-test
	out/ip63/kdsp-test
	out/ip63/kbd-test
out/ip63/kbd-test: hexy/tests/kbd.c hexy/ip63/hxkbd.h n64/common/tty-key.h $(PMAX)/bios/ps2_keyboard.c $(PMAX)/bios/ps2_keyboard.h $(PMAX)/bios/myfpga_input_decode.c $(PMAX)/bios/myfpga_input.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -I$(PMAX)/bios -I$(PMAX)/firmware/tang-boot $(filter %.c,$^) -o $@
out/ip63/kdsp-test: hexy/tests/kdsp.c hexy/ip63/hxkdsp.h n64/ip64/kdsp.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@
out/ip63/efs-write-test: hexy/tests/efs-write.c hexy/ip63/efs-write.h hexy/ip63/hx.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@
out/ip63/sd-dma-test: hexy/tests/sd-dma.c hexy/ip63/sd-dma.h hexy/ip63/sd-queue.h hexy/ip63/hx.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@
out/ip63/spi-byte-test: hexy/tests/spi-byte.c hexy/ip63/spi-byte.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@
out/ip63/arith-test: hexy/tests/arith.c hexy/ip63/arith.c
	@mkdir -p $(@D)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@

# Build precisely the source-built IRIX 6.5 programs referenced by the EFS.
IP63_USER_FILES = $(shell awk '$$5 ~ /^out\/(dev\/irix65|ip63\/bin)\// {print $$5}' hexy/efs/root.proto)
ip63-userland:
	$(MAKE) -f hexy/ido/user.mk $(IP63_USER_FILES)

# Standalone recovery system. No SDK image, SD access or UART is needed.
.PHONY: ip63-rescue
ip63-rescue: ip63-kernel ip63-userland mkfs_efs out/proclaim-src/.stage
	$(MAKE) -f hexy/ido/user.mk out/ip63/bin/hxupdate $(addprefix out/dev/irix65/bin/,uadmin dd chmod cksum)
	$(MAKE) -f n64/user/Makefile USER65=out/dev/irix65 route proclaim
	$(MAKE) -f hexy/rescue/rescue.mk rescue

.PHONY: ip63-rescue-test
ip63-rescue-test: out/ip63/test-rescue out/ip63/test-rescue-dma
	out/ip63/test-rescue-dma
	python3 -B hexy/rescue/test.py $<
out/ip63/test-rescue-dma: hexy/rescue/test-dma.c hexy/rescue/card.c hexy/rescue/io.h \
    hexy/ip63/spi.c hexy/ip63/spi-byte.h $(PMAX)/firmware/tang-boot/sd.c $(PMAX)/firmware/tang-boot/sd.h \
    $(PMAX)/bios/myfpga_partitions.c $(PMAX)/bios/myfpga_partitions.h
	@mkdir -p $(@D)
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -I$(PMAX)/firmware/tang-boot -I$(PMAX)/bios $< -o $@
out/ip63/test-rescue: hexy/rescue/test-client.c hexy/rescue/update.c hexy/rescue/io.h
	@mkdir -p $(@D)
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror $< -o $@

ip63-early-efs: ip63-early mkfs_efs
	@set -e; tmp=$$(mktemp -d out/ip63/efs.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	 SOURCE_DATE_EPOCH=946684800 $(MKFS_EFS) -q "$$tmp/early" 32768 512 1 32 511 1 1 hexy/efs/early.proto; \
	 $(EFSCAT) "$$tmp/early" /unix | cmp - out/ip63/out/early.elf; \
	 mv "$$tmp/early" out/ip63/early.efs

ip63-user-efs: ip63-rootfs out/ip63/o32
	@set -e; tmp=$$(mktemp -d out/ip63/efs.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	 sed 's|init l--777 0 0 ../sbin/init|init ---755 0 0 out/ip63/o32|' hexy/efs/root.proto > "$$tmp/o32.proto"; \
	 SOURCE_DATE_EPOCH=946684800 $(MKFS_EFS) -q "$$tmp/o32" 32768 512 1 32 511 1 1 "$$tmp/o32.proto"; \
	 $(EFSCAT) "$$tmp/o32" /etc/init | cmp - out/ip63/o32; \
	 mv "$$tmp/o32" out/ip63/o32.efs

ip63-debug: ip63-rootfs
	$(IP63_MAKE) out/ip63/out/direct.elf

.PHONY: ip63-fault-debug
ip63-fault-debug: ip63-debug
	$(IP63_MAKE) out/ip63/out/fault.elf

.PHONY: ip63-io-debug ip63-mix-debug
ip63-io-debug: ip63-debug
	sed 's|init l--777 0 0 ../sbin/init|init l--777 0 0 ../sbin/hxcheck|' hexy/efs/root.proto >out/ip63/io.proto
	SOURCE_DATE_EPOCH=946684800 $(MKFS_EFS) -q out/ip63/io.efs.new 32768 512 1 32 511 1 1 out/ip63/io.proto
	mv out/ip63/io.efs.new out/ip63/io.efs

ip63-mix-debug: ip63-io-debug
	$(MAKE) -f hexy/ido/user.mk out/ip63/bin/hxmix
	sed 's|out/ip63/bin/hxcheck|out/ip63/bin/hxmix|' out/ip63/io.proto >out/ip63/mix.proto
	SOURCE_DATE_EPOCH=946684800 $(MKFS_EFS) -q out/ip63/mix.efs.new 32768 512 1 32 511 1 1 out/ip63/mix.proto
	mv out/ip63/mix.efs.new out/ip63/mix.efs

.PHONY: ip63-net-debug
ip63-net-debug: ip63-io-debug
	$(MAKE) -f hexy/ido/user.mk out/ip63/bin/hxnetcheck
	sed 's|out/ip63/bin/hxcheck|out/ip63/bin/hxnetcheck|' out/ip63/io.proto >out/ip63/net.proto
	SOURCE_DATE_EPOCH=946684800 $(MKFS_EFS) -q out/ip63/net.efs.new 32768 512 1 32 511 1 1 out/ip63/net.proto
	mv out/ip63/net.efs.new out/ip63/net.efs

# No network, device access or FPGA programming. Extract a bundle into a
# fresh directory on the Linux Verilator host, then run bash run.sh there.
IP63_BUNDLES := $(addprefix ip63-bundle-,early mmu user ebr signals debug boot shell long)
.PHONY: $(IP63_BUNDLES)
ip63-bundle-early: ip63-early-efs
ip63-bundle-mmu ip63-bundle-signals ip63-bundle-debug: ip63-debug
ip63-bundle-user ip63-bundle-ebr: ip63-debug ip63-user-efs
ip63-bundle-boot ip63-bundle-shell ip63-bundle-long: ip63-rootfs ip63-audit
$(IP63_BUNDLES):
	sh hexy/tests/pack.sh $(patsubst ip63-bundle-%,%,$@)

.PHONY: ip63-check
ip63-check: ip63-host-test ip63-audit ip63-rootfs out/ip63/o32
	python3 hexy/tests/user.py "$(PMAX)" "$(IP63_TOOL)readelf" "$(EFSCAT)"

.PHONY: ip63-check-card
ip63-check-card:
	python3 hexy/tests/image.py out/ip63/card.img out/ip63/root.efs "$(BIOS)"

.PHONY: ip63-bundle-peripherals
ip63-bundle-peripherals: ip63-check
	bash hexy/tests/pack-suite.sh

# Reuse the exact IP63 EFS or an archived acceptance build. No hardware I/O.
IP63_FULL_SOURCE ?= out/ip63/peripherals/rc4
IP63_FULL_DIR ?= out/ip63/full-v2
IP63_FULL_SDK ?= out/dev/usb-irix65
.PHONY: ip63-full-rootfs
ip63-full-rootfs: mkfs_efs
	python3 hexy/efs/full.py --sdk "$(IP63_FULL_SDK)" --candidate "$(IP63_FULL_SOURCE)" --output "$(IP63_FULL_DIR)"

.PHONY: ip63-rootfs65 ip63-check-rootfs65
ip63-rootfs65: ip63-rootfs
	python3 hexy/efs/full.py --multi --sdk "$(IP63_FULL_SDK)" --candidate out/ip63 --output out/ip63/multi

ip63-check-rootfs65: ip63-rootfs65
	python3 hexy/efs/check-multi.py "$(IP63_FULL_SDK)" out/ip63/multi

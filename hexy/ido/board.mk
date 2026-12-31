PMAX ?= ../pmax
# Reuse the UP/no-PROM o32 overlays in a private tree. Specialize device
# registration and machine code with the IP63-only patches below.
RULES += hexy/ido/board.mk hexy/ido/slots.sh
$(D)/%.patch: n64/ip64/%.patch hexy/ido/board.mk
	@mkdir -p $(@D)
	sed -e 's/CPU_IP64 64/CPU_IP63 63/g' -e 's/IP64/IP63/g;s/ip64/ip63/g;s/n64_/ip63_/g;s/IP63_RDRAM_BYTES/IP63_RAM_BYTES/g' $< >$@
PATCHES += $(D)/platform.patch $(D)/board.patch
BOARD_HEADER := hexy/ip63/IP63.h
BOARD := hexy/entry.s hexy/early.c hexy/ip63/IP63.c hexy/ip63/cache.s n64/common/sync_o32.s \
         hexy/ip63/vardisk.c $(K)/io/ram.c
DRIVERS := hexy/ip63/sd.c hexy/ip63/uart.c hexy/ip63/hxio.c n64/ip64/kdsp.c
$(D)/obj/kdsp.o: n64/ip64/kdsp.h n64/ip64/include/sys/hdsp.h n64/ip64/include/dmedia/audio.h
$(D)/obj/hxpcm.o: n64/ip64/kdsp.h hexy/ip63/hxkdsp.h
BOARD += hexy/ip63/hxfb.c hexy/ip63/hxinput.c hexy/ip63/hxpcm.c hexy/ip63/hxnet.c
$(D)/obj/hxfb.o: EXTRA = -I$(PMAX)/bios
$(D)/obj/hxfb.o: $(PMAX)/bios/font.h
$(addprefix $(D)/obj/,IP63.o uart.o sd.o hxio.o hxnet.o hxfb.o hxinput.o hxpcm.o): hexy/ip63/hx.h hexy/ip63/hxkern.h

$(D)/obj/diagnostic.o: hexy/entry.s $(D)/assym.h
	$(ICC) $(AF) -DEARLY_ONLY -c $< -o $@
$(D)/obj/diag-early.o: hexy/early.c $(D)/.stage
	$(ICC) $(CF) -DEARLY_ONLY -c $< -o $@
$(D)/out/early.elf: $(D)/obj/diagnostic.o $(D)/obj/diag-early.o $(LINK_SCRIPT)
	$(M)ld -EB -m elf32ebmip -G 8 -s -T $(LINK_SCRIPT) -o $@ $(filter %.o,$^)

BOARD_EXTRA := $(D)/arith.o $(D)/spi.o $(D)/sd-burst.o
IP63_CC = $(M)gcc -EB -mips2 -mabi=32 -mfp32 -G0 -fno-pic -mno-abicalls -ffreestanding -O2 -Wall -Werror
$(D)/arith.o: hexy/ip63/arith.c
	$(IP63_CC) -c $< -o $@
$(D)/spi.o: hexy/ip63/spi.c hexy/ip63/spi-byte.h $(PMAX)/firmware/tang-boot/sd.c $(PMAX)/firmware/tang-boot/sd.h $(PMAX)/bios/myfpga_partitions.c $(PMAX)/bios/myfpga_partitions.h hexy/ido/board.mk
	$(IP63_CC) -DHEXY_SD_INSTALL -DIP63_SD_DMA -ffunction-sections -I$(PMAX)/firmware/tang-boot -I$(PMAX)/bios -c $< -o $@.all
	$(M)ld -EB -m elf32ebmip -r --gc-sections -u ip63_disk -u ip63_disk_read \
	    -u ip63_disk_write -u ip63_disk_writable -u ip63_capacity \
	    -u ip63_sd_retries -u ip63_sd_late -u ip63_disk_dma_base -u sd_ticks -o $@ $@.all
$(D)/sd-burst.o: $(PMAX)/firmware/sd_install_burst.c $(PMAX)/firmware/tang-boot/sd.h
	$(IP63_CC) -DHEXY_SD_INSTALL -c $< -o $@
$(D)/obj/sd.o: n64/common/raw-root.h n64/ip64/diskio.h hexy/ip63/sd-dma.h hexy/ip63/sd-queue.h

# The direct Verilator fixture supplies zeroed RAM. The normal BIOS image
# still executes the full IRIX low-memory initialization.
$(D)/startup-rtl.o: $(K)/os/startup.c $(D)/.stage
	$(ICC) $(CF) -D_SYSTEM_SIMULATION -c $< -o $@
$(D)/out/direct.elf: $(D)/out/unix.ip63 $(D)/startup-rtl.o
	$(M)ld -EB -m elf32ebmip -G 8 -T $(LINK_SCRIPT) -o $@ \
	    $(subst $(D)/obj/startup.o,$(D)/startup-rtl.o,$(link_objects)) $(BOARD_EXTRA) $(D)/optional.a
	$(M)objcopy -O binary $@ $(D)/direct.bin

# Set-2 and 3-byte packet decoders shared with the BE firmware.
BOARD_EXTRA += $(D)/decoder.o $(D)/ps2-keyboard.o
$(D)/obj/hxinput.o: EXTRA = -I$(PMAX)/bios
$(D)/obj/hxinput.o: $(PMAX)/bios/myfpga_input.h $(PMAX)/bios/ps2_keyboard.h hexy/ip63/hxkbd.h
$(D)/decoder.o: $(PMAX)/bios/myfpga_input_decode.c $(PMAX)/bios/myfpga_input.h
	$(IP63_CC) -c $< -o $@
$(D)/ps2-keyboard.o: $(PMAX)/bios/ps2_keyboard.c $(PMAX)/bios/ps2_keyboard.h $(PMAX)/bios/myfpga_input.h $(PMAX)/bios/bios.h hexy/ido/board.mk
	$(IP63_CC) -I$(PMAX)/firmware/tang-boot -ffunction-sections -fdata-sections -c $< -o $@.all
	$(M)ld -EB -m elf32ebmip -r --gc-sections -u bios_ps2_init -o $@ $@.all

# Faults are compiled only in these two private objects for direct simulation.
$(D)/test-%.o: hexy/ip63/%.c $(D)/.stage hexy/ip63/hx.h hexy/ip63/hxkern.h
	$(ICC) $(CF) -I$(PMAX)/bios -DHX_FAULT_TEST -c $< -o $@
fault_objects = $(subst $(D)/obj/hxio.o,$(D)/test-hxio.o,$(subst $(D)/obj/hxfb.o,$(D)/test-hxfb.o,$(link_objects)))
$(D)/out/fault.elf: $(D)/out/direct.elf $(D)/test-hxfb.o $(D)/test-hxio.o
	$(M)ld -EB -m elf32ebmip -G 8 -T $(LINK_SCRIPT) -o $@ \
	    $(subst $(D)/obj/startup.o,$(D)/startup-rtl.o,$(fault_objects)) $(BOARD_EXTRA) $(D)/optional.a
	$(M)objcopy -O binary $@ $(D)/fault.bin

# Isolated simulator kernels. Never substitute test objects in /unix.
$(D)/te-alloc.o: NET_TEST = -DHX_RX_ALLOC_TEST
$(D)/te-pio.o: NET_TEST = -DHX_NO_DMA_MEMORY
$(D)/te-4.o: NET_TEST = -DHX_RX_BUDGET=4
$(D)/te-16.o: NET_TEST = -DHX_RX_BUDGET=16
$(D)/te-%.o: hexy/ip63/hxnet.c $(D)/.stage hexy/ip63/hx.h hexy/ip63/hxkern.h hexy/ido/board.mk
	$(ICC) $(CF) $(NET_TEST) -c $< -o $@
$(D)/out/te-%.elf: $(D)/out/direct.elf $(D)/te-%.o
	$(M)ld -EB -m elf32ebmip -G 8 -T $(LINK_SCRIPT) -o $@ \
	    $(subst $(D)/obj/hxnet.o,$(D)/te-$*.o,$(subst $(D)/obj/startup.o,$(D)/startup-rtl.o,$(link_objects))) $(BOARD_EXTRA) $(D)/optional.a
	$(M)objcopy -O binary $@ $(D)/te-$*.bin

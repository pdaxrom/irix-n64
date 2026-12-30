IDO_TARGET := IP63
include n64/ido/Makefile
R := $(D)/rescue
FW := $(PMAX)/firmware
SRC := hexy/rescue

.PHONY: rescue
rescue: $(R)/hg.elf
	@echo "HexyCore IRIX RAM rescue: $<"

$(R):
	mkdir -p $@
$(R)/root.proto: hexy/efs/root.proto $(SRC)/rescue.mk | $(R)
	awk 'NR==2 {$$1=12288} $$1!="unix" {print} \
	    $$1=="etc" {print "        netstart ---755 0 0 n64/efs/netstart"} \
	    $$1=="usr" {print "        etc l--777 0 0 ../sbin"} \
	    $$1=="hxcheck" { \
	    print "        dd ---755 0 0 out/dev/irix65/bin/dd"; \
	    print "        chmod ---755 0 0 out/dev/irix65/bin/chmod"; \
	    print "        cksum ---755 0 0 out/dev/irix65/bin/cksum"; \
	    print "        [ l--777 0 0 test"; \
	    print "        route ---755 0 0 out/dev/irix65/ip64-user/route"; \
	    print "        proclaim ---755 0 0 out/dev/irix65/ip64-user/proclaim"; \
	    print "        hxupdate ---700 0 0 out/ip63/bin/hxupdate"; \
	    print "        uadmin ---700 0 0 out/dev/irix65/bin/uadmin" }' $< > $@

$(R)/root.efs: $(R)/root.proto $(D)/bin/hxupdate $(addprefix out/dev/irix65/bin/,uadmin dd chmod cksum) \
    n64/efs/netstart out/dev/irix65/ip64-user/route out/dev/irix65/ip64-user/proclaim \
    $(shell awk '$$2 ~ /^---/ && $$1 != "unix" { print $$5 }' hexy/efs/root.proto) out/macos-efs/mkfs_efs
	SOURCE_DATE_EPOCH=946684800 out/macos-efs/mkfs_efs -q $@.new 12288 512 1 32 511 1 1 $<
	out/macos-efs/efscat $@.new /sbin/hxupdate | cmp - $(D)/bin/hxupdate
	mv $@.new $@
$(R)/root.o: $(R)/root.efs
	printf '.section .rodata,"a"\n.balign 512\n.globl rescue_efs,rescue_end\nrescue_efs:\n.incbin "$<"\nrescue_end:\n' | $(M)as -EB -mips2 -32 -o $@ -

$(R)/sd.o: hexy/ip63/sd.c hexy/ip63/sd-dma.h
$(R)/hxio.o: hexy/ip63/hxio.c
$(R)/driver.o: $(SRC)/driver.c
$(R)/sd.o $(R)/hxio.o $(R)/driver.o: $(SRC)/io.h $(SRC)/rescue.mk $(D)/.stage hexy/ip63/hxkern.h hexy/ip63/hx.h | $(R)
	$(ICC) $(CF) -DIP63_RESCUE -c $(filter %.c,$^) -o $@

$(R)/card.o: $(SRC)/card.c $(SRC)/io.h $(SRC)/rescue.mk hexy/ip63/spi.c hexy/ip63/spi-byte.h \
    $(FW)/tang-boot/sd.c $(FW)/tang-boot/sd.h $(PMAX)/bios/myfpga_partitions.c $(PMAX)/bios/myfpga_partitions.h | $(R)
	$(IP63_CC) -DHEXY_SD_INSTALL -DIP63_SD_DMA -I$(FW)/tang-boot -I$(PMAX)/bios -c $< -o $@

rescue_objects = $(subst $(D)/obj/sd.o,$(R)/sd.o,$(subst $(D)/obj/hxio.o,$(R)/hxio.o,$(link_objects)))
$(R)/unix.sd: $(D)/out/$(IMAGE) $(addprefix $(R)/,sd.o hxio.o driver.o card.o root.o) $(SRC)/rescue.mk
	$(M)ld -EB -m elf32ebmip -G 8 -T $(LINK_SCRIPT) -Map $(R)/kernel.map -o $(R)/unix.ip63 \
	    $(rescue_objects) $(filter-out $(D)/spi.o,$(BOARD_EXTRA)) $(R)/driver.o $(R)/card.o \
	    $(R)/root.o $(D)/optional.a
	! $(M)nm $(D)/out/$(IMAGE) | grep ' rescue_'
	$(M)nm $(R)/unix.ip63 | grep ' rescue_ioctl$$'
	$(M)strip -o $@ $(R)/unix.ip63
$(R)/hg.elf: $(R)/unix.sd hexy/tang/hg-boot.py
	python3 hexy/tang/hg-boot.py --rescue $<

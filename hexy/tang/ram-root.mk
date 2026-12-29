# Run after make ip63-multi. No serial port, media access or normal ELF edits.
IDO_TARGET := IP63
include n64/ido/Makefile
MU := $(D)/tang11/multi
BASE := $(D)/tang11/release2
RAM_EFS ?= $(D)/multi/root.efs
.PHONY: ram-root
ram-root: $(MU)/hg.elf
$(MU)/view.bin: $(BASE)/root.efs $(RAM_EFS) hexy/tang/ram-root.py
	@mkdir -p $(@D)
	umask 077; python3 hexy/tang/ram-root.py $(filter %.efs,$^) $@
$(MU)/view.o: $(MU)/view.bin
	printf '.section .rodata,"a"\n.balign 4\n.globl ram_root\nram_root:\n.incbin "$<"\n' | $(M)as -EB -mips2 -32 -o $@ -
$(MU)/ram-root.o: hexy/tang/ram-root.c
	@mkdir -p $(@D)
	$(IP63_CC) -c $< -o $@
$(MU)/hg.elf: $(MU)/view.o $(MU)/ram-root.o $(D)/out/$(IMAGE) hexy/tang/hg-boot.py hexy/tang/ram-root.mk
	$(M)strip -o $(MU)/normal.sd $(D)/out/$(IMAGE)
	out/macos-efs/efscat $(RAM_EFS) /unix | cmp - $(MU)/normal.sd
	$(M)ld -EB -m elf32ebmip -G 8 -T $(LINK_SCRIPT) -Map $(MU)/kernel.map --wrap=ip63_disk_read \
	    -o $(MU)/unix.ip63 $(link_objects) $(BOARD_EXTRA) $(filter %.o,$^) $(D)/optional.a
	! $(M)nm $(MU)/unix.ip63 | grep ' sd_write'
	python3 hexy/tests/audit.py --pmax "$(PMAX)" --nm "$(M)nm" --report $(MU)/isa.tsv --map $(MU)/kernel.map $(MU)/unix.ip63
	$(M)strip -o $(MU)/unix.sd $(MU)/unix.ip63
	python3 hexy/tang/hg-boot.py $(MU)/unix.sd --multi

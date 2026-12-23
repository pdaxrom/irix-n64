# Invoked from out/ by the top-level makefile.
export N64_INST ?= $(HOME)/Library/n64-toolchain
N64_ROM_TITLE = "IRIX 6.5.7m IP64"
N64_ROM_ELFCOMPRESS = 0
N64_ROM_EXPANSIONPAK = required
BUILD_DIR = .
.PHONY: all
all: irix.z64
	@test "$$(od -An -tx1 -N4 $< | tr -d '[:space:]')" = 80371240
include $(N64_INST)/include/n64.mk

# mlsetup clears BSS while running on IRIX's initialized interrupt stack.
irix.elf: unix.n64 ../n64/Makefile
	@$(N64_NM) -a $< | awk '$$3=="intstack" && $$2=="D" {stack=1} \
	    $$3=="_end" && $$1 < "807d8000" {fits=1} END {exit !(stack && fits)}' || \
	    { echo "Check IP64 interrupt stack and RDRAM layout" >&2; exit 1; }
	cp $< $@

# GDB 16 aborts when reading IRIX's .mdebug. Keep the ordinary symbols.
diag.elf: irix.elf
	$(N64_OBJCOPY) -R .mdebug $< $@

QEMU ?= qemu-system-mips64
TIMEOUT ?= timeout
GDB = $(N64_GCCPREFIX_TRIPLET)gdb
MODES ?= 0 1 2 3 4
.PHONY: test
test: diag.elf all
	@set -e; entry=$$($(N64_NM) -a diag.elf | awk '$$3 == "n64_start" {print $$1}'); \
	end=$$($(N64_NM) -a diag.elf | awk '$$3 == "_end" {print $$1}'); \
	test -n "$$entry" && test -n "$$end"; \
	for mode in $(MODES); do \
	    ram=128M; if test $$mode = 1 || test $$mode -ge 5; then ram=8M; fi; \
	    initentry=0; seconds=15; \
	    if test $$mode -ge 6; then \
	        seconds=60; \
	        $(N64_GCCPREFIX_TRIPLET)readelf -hl init > init.headers; \
	        grep -q ELF32 init.headers && grep -q 'big endian' init.headers && grep -q MIPS init.headers || exit 1; \
	        if grep -qE 'INTERP|DYNAMIC' init.headers; then echo "Static init required"; exit 1; fi; \
	        initentry=$$(awk '/Entry point address:/{print $$4}' init.headers); test -n "$$initentry"; \
	    fi; \
	    $(GDB) -nx -batch diag.elf -x ../n64/target.gdb \
	      -ex "set \$$initentry=$$initentry" -ex "set \$$mode=$$mode" -ex "set \$$limit=0xffffffff$$end" \
	      -ex "target remote | $(TIMEOUT) -s KILL $$seconds $(QEMU) -M malta -cpu VR5432 -m $$ram -device loader,addr=0xffffffff$$entry,cpu-num=0 -kernel irix.elf.stripped -display none -net none -nodefaults -S -gdb stdio -monitor none -serial none" \
	      -x ../n64/smoke.gdb > test-$$mode.log 2>&1 || { cat test-$$mode.log; exit 1; }; \
	      if grep -q 'restore: memory write failed' test-$$mode.log; then cat test-$$mode.log; exit 1; fi; \
	      grep -v "^Restoring binary file" test-$$mode.log; grep -q "^PASS case $$mode" test-$$mode.log; \
	      if test $$mode -eq 8; then \
	          grep -q 'init died (why = 2, what = 0xb) image=init' test-$$mode.log; \
	          grep -Eq 'IP64 PID 1 epc=0*1234000 .*badva=0*1234000 ' test-$$mode.log; \
	          grep -q 'IP64 PID 1 ra=.* sp=.* gp=.* t9=.* a0=.* v0=' test-$$mode.log; \
	      elif test $$mode -ge 6; then \
	          awk -f ../n64/tests/tty.awk test-$$mode.log; \
	      fi; \
	done

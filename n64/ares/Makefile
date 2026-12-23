# Run from the repository root. Build only ares and the Nintendo 64 core.
ARES ?= out/ares
REV = 99a40a48677075c4b6b120ef69c656fe48fbed98
B = out/ip64-ares
A = $(ARES)/ares
N = $(ARES)/nall/nall
T = $(ARES)/thirdparty
ifeq ($(shell uname -s),Darwin)
LDLIBS += -framework CoreFoundation
endif
CPPFLAGS += -I$(B) -isystem $(A) -isystem $(ARES) -isystem $(ARES)/nall -isystem $(T)
CXXFLAGS += -std=c++20 -O2 -DNDEBUG -Wno-deprecated-declarations -MD -MP
OBJ = $(addprefix $(B)/,n64.o core.o nall.o sm5k.o dip.o co.o jit.o)
.DEFAULT_GOAL := all
.PHONY: all check-ares
all: $(B)/ip64

check-ares:
	@test "$$(git -C $(ARES) rev-parse HEAD)" = "$(REV)" || { echo "Use ares $(REV) in $(ARES)"; exit 1; }

$(B): | check-ares
	mkdir -p $@/n64/system
$(B)/ip64: $(OBJ) $(B)/main.o
	$(CXX) $^ $(LDLIBS) -o $@

# Patch private copies. A failed hunk must stop the build, even under -j.
.DELETE_ON_ERROR:
PATCHED = $(B)/n64/accuracy.hpp $(B)/n64/system/system.cpp $(B)/n64/pi/bus.hpp $(B)/ares/ares.cpp.in
$(PATCHED): $(B)/%: $(A)/% n64/ares/headless.patch | $(B)
	mkdir -p "$(@D)"
	cp "$<" "$@"
	git apply -p2 --directory=$(B) --include="$@" n64/ares/headless.patch
	! cmp -s "$<" "$@"

$(B)/core.cpp: $(B)/ares/ares.cpp.in
	grep -q '"$(REV)"' $<
	cp $< $@
$(B)/core.o: $(B)/core.cpp
$(B)/n64.o: $(A)/n64/n64.cpp $(B)/n64/accuracy.hpp $(B)/n64/system/system.cpp
$(B)/main.o: CPPFLAGS += -idirafter $(N64_INST)/mips64-elf/include
$(B)/main.o: n64/ares/main.cpp $(B)/n64/accuracy.hpp
$(B)/nall.o: $(N)/nall.cpp
$(B)/dip.o: $(A)/component/arcade/dip-switches.cpp
$(B)/sm5k.o: $(A)/component/processor/sm5k/sm5k.cpp
$(B)/co.o: $(ARES)/libco/libco.c
$(B)/jit.o: $(T)/sljit/sljit_src/sljitLir.c
$(B)/co.o $(B)/jit.o: | $(B)
	$(CC) $(CPPFLAGS) -O2 -c $< -o $@
$(filter-out $(B)/co.o $(B)/jit.o,$(OBJ)) $(B)/main.o: | $(B)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

-include $(wildcard $(B)/*.d)

# The diagnostic cartridge reports a 128 MiB MX66L1G45G, firmware 1.13.
N64CART ?= $(HOME)/Work/N64/N64cart
ROMFS = $(N64CART)/fw/romfs
EFS ?= out/irix.efs
ARES_NET ?= 0
ARES_ROUTE ?= 0
ARES_DHCP ?= $(if $(filter 0,$(DHCP)),0,$(ARES_ROUTE))
ARES_REBIND ?= 0
# Cover both test accounts in the standard multiuser video matrix.
ARES_TELNET ?= $(if $(filter 32,$(ARES_DEPTH)),root,user)
SUFFIX = $(if $(filter 1,$(ARES_NET)),-net)
FLASH = $(B)/cart$(SUFFIX).bin
$(B)/pack: n64/tests/root.c n64/ip64/romfs.c n64/ip64/cart.h $(ROMFS)/romfs.c $(ROMFS)/romfs.h | $(B)
	$(CC) -std=c99 -DFLASH_MIB=128 -DFW=42444 -In64/ip64 -I$(ROMFS) n64/tests/root.c n64/ip64/romfs.c $(ROMFS)/romfs.c -o $@
$(FLASH): $(EFS) $(B)/pack
	umask 077; tmp=$@.$$$$; $(B)/pack $< $$tmp && mv $$tmp $@

# Only PI reads in the N64cart register window have adjustable latency.
# The default of 250 cycles matches upstream. No guest timing hooks.
$(B)/n64.o $(B)/main.o: $(B)/n64/pi/bus.hpp

.PHONY: fetch test
fetch:
	test ! -e "$(ARES)"
	git init -q "$(ARES)"
	git -C "$(ARES)" fetch --depth 1 https://github.com/ares-emulator/ares.git $(REV)
	git -C "$(ARES)" checkout --detach FETCH_HEAD

ARES_IMAGE ?= irix
CART_USB ?= 1
ARES_MODES ?= $(if $(filter 1,$(CART_POLL)),P M,P I U)
PI_CYCLES ?= 250
PIF = $(A)/System/Nintendo 64/pif.ntsc.rom
N64_INST ?= $(HOME)/Library/n64-toolchain
ROM = out/$(ARES_IMAGE)
# Archived P0-10/11 images print an uncached checksum for comparison.
$(B)/$(ARES_IMAGE).sum: $(ROM).elf n64/ares/Makefile | $(B)
	@set -e; tmp=$@.$$$$; \
	"$(N64_INST)/bin/mips64-elf-objcopy" -j .text -O binary $< $$tmp.bin; \
	test -s $$tmp.bin; \
	od -An -v -tu1 $$tmp.bin | awk 'BEGIN { a = 1 } \
	    { for (i=1; i<=NF; ++i) { a = (a+$$i)%65521; b = (b+a)%65521 } } \
	    END { printf "%04x%04x\n", b, a }' > $$tmp; \
	mv $$tmp.bin $@.bin; mv $$tmp $@
# Several boot suites may use the same image concurrently. Publish a
# complete set of addresses before any frontend can start without probes.
$(B)/$(ARES_IMAGE).pcs: $(ROM).elf n64/ares/trace.awk n64/ares/Makefile | $(B)
	@set -e; tmp=$@.$$$$; \
	"$(N64_INST)/bin/mips64-elf-objdump" -d $< | awk -f n64/ares/trace.awk > $$tmp; \
	test -s $$tmp; mv $$tmp $@
test: $(B)/ip64 $(FLASH) $(ROM).z64 $(ROM).elf $(B)/$(ARES_IMAGE).sum $(B)/$(ARES_IMAGE).pcs
	@set -e; test -r "$(PIF)"; \
	pcs=$$(cat $(B)/$(ARES_IMAGE).pcs); test -n "$$pcs"; \
	for mode in $(ARES_MODES); do \
	    log=$(B)/$(ARES_IMAGE)-$$mode-$(PI_CYCLES)$(SUFFIX)$(if $(BOOT_IO),-$(BOOT_IO)); \
	    echo "Booting $(ROM).z64 mode=$$mode PI=$(PI_CYCLES) log=$$log.log"; \
	    IP64_VIDEO=$(ARES_VIDEO) IP64_DEPTH=$(ARES_DEPTH) IP64_MULTI=$(ARES_MULTI) IP64_TELNET=$(ARES_TELNET) IP64_NTP=$(ARES_NTP) IP64_BOOT_IO=$(BOOT_IO) IP64_NET=$(ARES_NET) IP64_ROUTE=$(ARES_ROUTE) IP64_DHCP=$(ARES_DHCP) IP64_REBIND=$(ARES_REBIND) IP64_CART_USB=$(CART_USB) IP64_FRAME=$$log.png \
	        $(B)/ip64 "$(PIF)" $(ROM).z64 $(FLASH) $$mode $(PI_CYCLES) $$pcs \
	        >$$log.log 2>$$log.trace || { tail -15 $$log.log; tail -10 $$log.trace; exit 1; }; \
	    awk -v multi="$(ARES_MULTI)" -v account="$(ARES_TELNET)" -v ntp="$(ARES_NTP)" -v mode=$$mode -v io=$(BOOT_IO) -v net=$(ARES_NET) -v routed=$(ARES_ROUTE) -v dhcp=$(ARES_DHCP) -v cartUSB=$(CART_USB) \
	        -v sum=$$(cat $(B)/$(ARES_IMAGE).sum) -f n64/ares/check.awk $$log.log $$log.trace; \
	done

# Run from the repository root. Build only ares and the Nintendo 64 core.
include n64/host.mk
ARES ?= out/ares
REV = 99a40a48677075c4b6b120ef69c656fe48fbed98
B = out/ip64-ares
A = $(ARES)/ares
N = $(ARES)/nall/nall
T = $(ARES)/thirdparty
ifeq ($(HOST_OS),Darwin)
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
PATCHED += $(B)/n64/rdp/rdp.cpp $(B)/n64/rdp/render.cpp
PATCHED += $(B)/n64/ai/ai.cpp
$(PATCHED): $(B)/%: $(A)/% n64/ares/headless.patch | $(B)
	mkdir -p "$(@D)"
	cp "$<" "$@"
	git apply -p2 --directory=$(B) --include="$@" n64/ares/headless.patch
	! cmp -s "$<" "$@"

$(B)/core.cpp: $(B)/ares/ares.cpp.in
	grep -q '"$(REV)"' $<
	cp $< $@
$(B)/core.o: $(B)/core.cpp
$(B)/n64.o: $(A)/n64/n64.cpp $(B)/n64/accuracy.hpp $(B)/n64/system/system.cpp \
            $(B)/n64/rdp/rdp.cpp $(B)/n64/rdp/render.cpp $(B)/n64/ai/ai.cpp
$(B)/main.o $(B)/cc-rss.o: CPPFLAGS += -idirafter $(N64_INST)/mips64-elf/include
$(B)/main.o $(B)/cc-rss.o: n64/ares/main.cpp $(B)/n64/accuracy.hpp
$(B)/cc-rss.o: CPPFLAGS += -DIP64_RSS_LAYOUT='"$(abspath $(RSS_LAYOUT))"'
$(B)/cc-rss.o: $(RSS_LAYOUT) n64/ares/rss.hpp
$(B)/cc-rss: $(OBJ) $(B)/cc-rss.o
	$(CXX) $^ $(LDLIBS) -o $@
$(B)/nall.o: $(N)/nall.cpp
$(B)/dip.o: $(A)/component/arcade/dip-switches.cpp
$(B)/sm5k.o: $(A)/component/processor/sm5k/sm5k.cpp
$(B)/co.o: $(ARES)/libco/libco.c
$(B)/jit.o: $(T)/sljit/sljit_src/sljitLir.c
$(B)/co.o $(B)/jit.o: | $(B)
	$(CC) $(CPPFLAGS) -O2 -c $< -o $@
$(filter-out $(B)/co.o $(B)/jit.o,$(OBJ)) $(B)/main.o $(B)/cc-rss.o: | $(B)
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
$(B)/pack: n64/tests/root.c n64/ip64/romfs.c n64/ip64/cart.h n64/ip64/bootenv.h $(ROMFS)/romfs.c $(ROMFS)/romfs.h | $(B)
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
ROM = out/$(ARES_IMAGE)

# Run each phase in a fresh emulator process. Never open the input file
# for writing, even when the guest explicitly requests a writable root.
ROMFS_TEST = out/dev/romfs-test
EFSCAT ?= out/macos-efs/efscat
# The writable runs use a private in-memory NOR copy. Only a normal
# shutdown is expected to produce an EFS image with a clean superblock.
# init writes its prefix separately. The exiting shell can print Hangup
# between "INIT: " and the run-level message on the shared UART.
POWER_TESTS = power-reboot power-shutdown power-reset power-reset-write
.PHONY: power $(POWER_TESTS)
power: $(POWER_TESTS)
$(POWER_TESTS): $(EFSCAT) $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS)
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(B)/power.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	log=$(B)/$(ARES_IMAGE)-$@; image=$(EFS); \
	export IP64_POWER=$(patsubst power-%,%,$@); \
	case $$IP64_POWER in \
	    reboot) export IP64_ROOT=romfs://irix.efs IP64_FLASH_OUT=$$tmp/final.bin;; \
	    reset-write) export IP64_ROOT=romfs://irix.efs IP64_POWER=reset;; \
	    shutdown) if test "$(CART_USB)" = 1; then \
	        image=$(POWER_MULTI); export IP64_MULTI=$(ARES_MULTI) IP64_VIDEO=320x240 IP64_DEPTH=16; \
	    fi;; \
	esac; \
	$(B)/pack "$$image" "$$tmp/cart.bin"; \
	$(B)/ip64 "$(PIF)" $(ROM).z64 "$$tmp/cart.bin" $(DEV_MODE) $(PI_CYCLES) >$$log.log 2>$$log.trace || \
	    { tail -14 $$log.log; tail -7 $$log.trace; exit 1; }; \
	case $$IP64_POWER in \
	    reboot) grep -Eq '^(INIT: )?New run level: 6' $$log.log; \
	        test "$$(grep -c '^EFS root mounted read-write ' $$log.log)" = 2; \
	        $(B)/pack --extract "$$tmp/final.bin" romfs://irix.efs > "$$tmp/final.efs"; \
	        $(EFSCAT) "$$tmp/final.efs" /proof | grep -qx WARM-PERSISTED;; \
	    shutdown) if test "$(CART_USB)" = 1; then grep -q '^IRIS console login: root' $$log.log; fi;; \
	esac; \
	if test "$$IP64_POWER" != reset; then grep -Eq '^(INIT: )?New run level: 0' $$log.log; fi; \
	echo "PASS $@ $$(grep '^Power:' $$log.trace)"

.PHONY: romfs-test
romfs-test: $(EFSCAT) $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS) $(ROMFS_TEST)/irix.efs
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(ROMFS_TEST)/run.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	input=$$tmp/base.bin; $(B)/pack $(EFS) "$$input" $(ROMFS_TEST)/irix.efs; \
	unset IP64_ROOTATIME; \
	for phase in write verify rw ro; do \
	    log=$(ROMFS_TEST)/$$phase.log; trace=$(ROMFS_TEST)/$$phase.trace; \
	    IP64_ROOT=romfs://dev/sdk.efs IP64_ROMFS=$$phase IP64_FLASH_OUT=$$tmp/$$phase.bin \
	        $(B)/ip64 "$(PIF)" $(ROM).z64 "$$input" $(DEV_MODE) $(PI_CYCLES) >$$log 2>$$trace || \
	        { tail -15 $$log; tail -8 $$trace; exit 1; }; \
	    grep -q '^romfs://dev/sdk\.efs bytes=' $$log; grep -q '^IP64 /romfs mounted' $$log; \
	    case $$phase in \
	        rw) grep -q '^IP64 halted' $$log; grep -q '^EFS root mounted read-write ' $$log;; \
	        *) grep -q '^ARES-DONE' $$log; grep -q '^EFS root mounted read-only ' $$log;; \
	    esac; \
	    case $$phase in \
	        write) grep -q '^ROMFS-PINNED' $$log; grep -q '^first' $$log; grep -q '^second' $$log;; \
	        verify) grep -q '^third' $$log; grep -q '^ROMFS-VERIFIED' $$log;; \
	        rw|ro) grep -q '^EFS-PERSISTED' $$log;; \
	    esac; \
	    case $$phase in \
	        write|rw) \
	            input=$$tmp/$$phase.bin; \
	            $(B)/pack --extract "$$input" romfs://irix.efs > "$$tmp/default.efs"; \
	            cmp "$(EFS)" "$$tmp/default.efs"; \
	            $(B)/pack --extract "$$input" romfs://dev/sdk.efs > "$$tmp/selected.efs"; \
	            if test "$$phase" = write; then \
	                cmp $(ROMFS_TEST)/irix.efs "$$tmp/selected.efs"; \
	            else \
	                $(EFSCAT) "$$tmp/selected.efs" /sdk/proof > "$$tmp/proof"; \
	                grep -qx 'EFS-PERSISTED' "$$tmp/proof"; \
	                original=$$($(EFSCAT) --atime $(ROMFS_TEST)/irix.efs /sdk/cart-test); \
	                test "$$original" = "$$($(EFSCAT) --atime "$$tmp/selected.efs" /sdk/cart-test)"; \
	            fi;; \
	        *) grep -qx 'NOR erase=0 program=0' $$trace;; \
	    esac; \
	    echo "PASS ROMFS $$phase $$(grep '^NOR ' $$trace)"; \
	done; \
	IP64_ROOTATIME=1 IP64_ROOT=romfs://dev/sdk.efs IP64_ROMFS=rw IP64_FLASH_OUT=$$tmp/atime.bin \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 "$$tmp/write.bin" $(DEV_MODE) $(PI_CYCLES) \
	    >$(ROMFS_TEST)/atime.log 2>$(ROMFS_TEST)/atime.trace; \
	grep -q '^IP64 halted' $(ROMFS_TEST)/atime.log; \
	$(B)/pack --extract "$$tmp/atime.bin" romfs://dev/sdk.efs > "$$tmp/atime.efs"; \
	test "$$original" != "$$($(EFSCAT) --atime "$$tmp/atime.efs" /sdk/cart-test)"; \
	echo "PASS rootatime default and opt-in $$(grep '^NOR ' $(ROMFS_TEST)/atime.trace)"

# Nodepdaindr points to the single IP64 node. Extract the node_freemem
# displacement from the load in this kernel, independent of the GP offset.
include n64/dev/profile.mk
DEV = $(if $(filter 1,$(WITH_N64)),$(SDK_DIR),$(DEV_DIR))
DEV_MODE = $(if $(filter 1,$(CART_POLL)),M,$(if $(filter 1,$(CART_USB)),U,I))
LOGIN_ENV = IP64_MULTI="$(ARES_MULTI)" IP64_VIDEO=320x240 IP64_DEPTH=16 IP64_CART_USB=$(CART_USB)

.PHONY: hid hid-direct
hid hid-direct: $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS)
	@set -eu; umask 077; log=$(B)/$@; \
	tmp=$$(mktemp -d $(B)/hid.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	$(B)/pack $(EFS) $$tmp/cart.bin; \
	$(LOGIN_ENV) IP64_INITSTATE=2 IP64_USBMODE=host IP64_STICK=$@ \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $$tmp/cart.bin U $(PI_CYCLES) >$$log.log 2>$$log.trace || \
	    { tail -30 $$log.log; tail $$log.trace; exit 1; }; \
	tail -28 $$log.log; grep '^USB $@ ' $$log.trace; grep -q '^ARES-DONE' $$log.log; \
	if test "$@" = hid-direct; then \
	    grep -q '^USB HID keyboard: device 1 interface 0 (/hw/ukbd0)' $$log.log; \
	    grep -q '^USB HID mouse: device 1 interface 0 (/hw/umouse0)' $$log.log; \
	    grep -q '^umouse0: buttons=0x00000001 delta=7,-1 wheel=1 reports=7' $$log.log; \
	    grep -q '^ukbd0: modifiers=0x00 keys= reports=7' $$log.log; exit 0; \
	fi; \
	if grep -q '^HID-FAILED' $$log.log; then exit 1; fi; \
	grep -q '^USB HID keyboard: device 2 interface 0 (/hw/ukbd0)' $$log.log; \
	grep -q '^USB HID keyboard: device 2 interface 5 (/hw/ukbd1)' $$log.log; \
	grep -q '^ukbd1: modifiers=0x00 keys= reports=4' $$log.log; \
	test "$$(grep -c '^usb0: HID addr=2 interface=5 LEDs:' $$log.log)" = 1; \
	grep -q '^USB HID mouse: device 2 interface 1 (/hw/umouse0)' $$log.log; \
	grep -q '^USB HID gamepad: device 2 interface 3 (/hw/ugamepad0)' $$log.log; \
	grep -q '^USB HID mouse: device 2 interface 0 (/hw/umouse0)' $$log.log; \
	grep -q '^umouse0: buttons=0x00000005 delta=-5,7 wheel=-1 reports=1' $$log.log; \
	grep -q '^umouse0: buttons=0x00000005 delta=0,0 wheel=0 reports=1' $$log.log; \
	grep -q '^umouse1: buttons=0x00000002 delta=1,-1 wheel=0 reports=1' $$log.log; \
	grep -q '^ugamepad0: buttons=0x00000801 hat=2 axes=-20,100,' $$log.log; \
	grep -q '^HID-PRIVATE' $$log.log; grep -q '^HID-REMOVED' $$log.log; \
	grep -q '^umouse0: buttons=0x00000001 delta=10,-3 wheel=0 reports=2' $$log.log; \
	grep -q '^ukbd0: modifiers=0x00 keys= reports=13' $$log.log

.PHONY: audio
audio: LOGIN_ENV = IP64_MULTI="$(ARES_MULTI)" IP64_CART_USB=$(CART_USB) \
                   IP64_VIDEO=$(or $(ARES_VIDEO),320x240) IP64_DEPTH=$(or $(ARES_DEPTH),16)
audio: $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS)
	@set -eu; umask 077; log=out/audio/run; \
	tmp=$$(mktemp -d out/audio/cart.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	$(B)/pack $(EFS) $$tmp/cart.bin; \
	$(LOGIN_ENV) IP64_AUDIO=out/audio/concert_a.wav IP64_INITSTATE=2 \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $$tmp/cart.bin \
	    $(DEV_MODE) $(PI_CYCLES) >$$log.log 2>$$log.trace || \
	    { tail -30 $$log.log; tail $$log.trace; exit 1; }; \
	tail -15 $$log.log; grep '^AI ' $$log.trace; \
	for hz in 44100 48000 32000; do \
	    grep -q "^N64 Audio Interface (AI): N64AI, stereo 16-bit PCM, $$hz Hz, 4 KDSP ports" $$log.log; \
	done; \
	grep -q '^    KDSP mixer: 0/4 playback ports in use, master on' $$log.log; \
	grep -q '^    KDSP mixer: 1/4 playback ports in use, master muted' $$log.log; \
	grep -q "^Device name 'N64AI' label 'Nintendo 64 Audio'" $$log.log; \
	grep -q "Interface name 'LineOut' label 'AV Out'" $$log.log; \
	grep -q '^44100\.000000 Hz .*48681818\.000000 Hz .*1/1104' $$log.log; \
	grep -q '^TONE-0' $$log.log; grep -q '^rate is now 48000\.000000' $$log.log; \
	grep -q '^STEREO-OK' $$log.log; \
	grep -q '^master N64AI on -6\.00 -12\.00 dB' $$log.log; \
	grep -q -- '-6\.000000 dB -12\.000000 dB' $$log.log; \
	grep -Eq '^port [0-9]+ child muted -inf 0\.00 dB' $$log.log; \
	grep -q '^MIX-OK' $$log.log

# Exercise the interface check at multiuser startup in both topologies.
USB_EFS ?= out/macos-efs/usb-test.efs
USB_NIC_CASES = rtl8150 rtlfault rtlrx rtlseq rtlpace rtldrop ecm
USB_CASES = flash hub hubplug hubcycle hubrw hubfail replug empty timeout stall invalid other off device $(USB_NIC_CASES)
USB_DMA_RUNS = usbh-dma-probe usbh-dma-read usbh-dma-write
USB_RUNS = $(addprefix usbh-,$(USB_CASES)) $(USB_DMA_RUNS)
.PHONY: usbhost umass $(USB_RUNS)
usbhost: $(USB_RUNS) volumes
include n64/ares/volumes.mk
umass: usbh-hubrw usbh-hubfail $(USB_DMA_RUNS)
$(B)/$(ARES_IMAGE)-host-multi.bin: $(MULTI_EFS)
$(B)/$(ARES_IMAGE)-host-umass.bin: $(USB_EFS)
$(B)/$(ARES_IMAGE)-host-multi.bin $(B)/$(ARES_IMAGE)-host-umass.bin: $(B)/pack
	umask 077; tmp=$@.$$$$; $(B)/pack $(filter-out $(B)/pack,$^) $$tmp && mv $$tmp $@
usbh-replug usbh-hubplug $(addprefix usbh-,$(USB_NIC_CASES)): $(B)/$(ARES_IMAGE)-host-multi.bin
usbh-hubrw usbh-hubfail $(USB_DMA_RUNS): $(B)/$(ARES_IMAGE)-host-umass.bin
.PHONY: uart-0 uart-1 uart-2
uart-0 uart-1 uart-2: $(B)/ip64 $(ROM).z64 $(B)/$(ARES_IMAGE)-host-multi.bin
	@set -eu; log=$(B)/$(ARES_IMAGE)-$@; \
	$(LOGIN_ENV) IP64_INITSTATE=2 IP64_UART_READERS=$(@:uart-%=%) IP64_USBMODE=host IP64_STICK=empty \
	    $(B)/ip64 "$(PIF)" $(ROM).z64 $(B)/$(ARES_IMAGE)-host-multi.bin U $(PI_CYCLES) \
	    >$$log.log 2>$$log.trace || { tail -8 $$log.log; tail -10 $$log.trace; exit 1; }; \
	grep '^UART readers=.* lines=128 ' $$log.trace
$(USB_RUNS): $(B)/ip64 $(ROM).z64 $(FLASH)
	@set -eu; testname=$(@:usbh-%=%); log=$(B)/$(ARES_IMAGE)-$@; \
	role=host; cart=$(FLASH); \
	unset IP64_USB_DMA_FAULT; \
	case $$testname in dma-*) export IP64_USB_DMA_FAULT=$${testname#dma-}; testname=hubrw;; esac; \
	case $$testname in \
	    off|device) role=$$testname;; \
	    hubrw|hubfail) cart=$(B)/$(ARES_IMAGE)-host-umass.bin;; \
	    replug|hubplug|rtl*|ecm) cart=$(B)/$(ARES_IMAGE)-host-multi.bin; export $(LOGIN_ENV) IP64_INITSTATE=2;; \
	esac; \
	IP64_USBMODE=$$role IP64_STICK=$$testname $(B)/ip64 "$(PIF)" $(ROM).z64 \
	    $$cart U $(PI_CYCLES) >$$log.log 2>$$log.trace || \
	    { tail -20 $$log.log; tail -10 $$log.trace; exit 1; }; \
	grep -q "^IP64 SRAM usbmode=$$role" $$log.log; grep -q '^ARES-DONE' $$log.log; \
	case $@ in \
	    usbh-dma-probe) grep -q '^usb0: disk transfers using PIO' $$log.log;; \
	    usbh-dma-*) grep -q '^usb0: disk PI DMA failed, using PIO' $$log.log;; \
	    usbh-hubrw) \
	        grep -q '^usb0: disk transfers using PI DMA' $$log.log; \
	        grep -q '^umass0: bulk OUT .*sie=18000200 .*recovered' $$log.log; \
	        grep -q '^umass0: bulk IN .*sie=80000200 .*recovered' $$log.log;; \
	esac; \
	if test "$$cart" = "$(B)/$(ARES_IMAGE)-host-multi.bin"; then \
	    grep -q '^IRIS console login: root' $$log.log; \
	    case $$testname in \
	        rtl*|ecm) grep -q '^usbn0: .* MAC=02:64:00:00:00:10' $$log.log; \
	            model=RTL8150; if test $$testname = ecm; then model="CDC ECM host"; fi; \
	            test "$$(grep -c "^N64cart USB Ethernet: usbn0, $$model" $$log.log)" = 2; \
	            grep -q '^N64cart USB Ethernet: usbn0, disconnected' $$log.log; \
	            ierr=0; if test $$testname = rtldrop; then ierr=1; fi; \
	            grep -Eq "^usbn0 +1500 +[^ ]+ +[^ ]+ +[0-9]+ +$$ierr +[0-9]+ +0 +0 +[0-9]+ +0" $$log.log; \
	            test "$$(grep -c '1 packets transmitted, 1 packets received' $$log.log)" = 3;; \
	        *) if grep -Eq 'proclaim|N64cart USB Ethernet|DHCPACK|ifconfig:|netstart:' $$log.log; then exit 1; fi;; \
	    esac; \
	fi; \
	case $$testname in \
	    off|device) ! grep -q 'usb0:' $$log.log || exit 1;; \
	    empty) grep -q '^usb0: N64cart' $$log.log; ! grep -q 'device connected' $$log.log || exit 1;; \
	    timeout) grep -q '^usb0: timeout' $$log.log;; \
	    stall) grep -q '^usb0: stalled' $$log.log;; \
	    invalid) grep -q '^usb0: no memory' $$log.log;; \
	    other) grep -q '^usb0: interface 0 class=ff/' $$log.log;; \
	    hub|hubplug|hubcycle|hubrw|hubfail) \
	        grep -q '^uhub0: 4 ports, full-speed hub addr=1, powered' $$log.log; \
	        if test $$testname = hubrw || test $$testname = hubfail; then \
	            grep -q '^UMASS-PASS' $$log.log; grep -q '^umass0: detached' $$log.log; \
	            if test $$testname = hubfail; then \
	                grep -q '^UMASS-EIO' $$log.log; \
	                grep -q '^umass0: write lba=273 blocks=3 sense=3 asc=c ascq=0' $$log.log; \
	            fi; \
	        fi; \
	        n=1; case $$testname in hubplug|hubrw|hubfail) n=2; grep -q '^uhub0: port3 device disconnected' $$log.log;; esac; \
	        if test $$testname = hubcycle; then n=2; grep -q '^uhub0: detached' $$log.log; fi; \
	        test "$$(grep -c '^uhub0: port3 device attached speed=full addr=2 vendor=1234 product=abcd' $$log.log)" = $$n; \
	        test "$$(grep -c '^usb0: addr 2 vid=1234 pid=abcd .* EP0=8 ' $$log.log)" = $$n; \
	        test "$$(grep -Ec '^usb0: mass storage SCSI bulk-only IN=83 OUT=0?2' $$log.log)" = $$n;; \
	    flash|replug) \
	        if test $$testname = replug; then \
	            grep -q '^usb0: disconnected' $$log.log; \
	            size=64; \
	        else size=8; fi; \
	        grep -q "^usb0: addr 1 vid=1234 pid=abcd .* EP0=$$size " $$log.log; \
	        grep -Eq '^usb0: mass storage SCSI bulk-only IN=83 OUT=0?2' $$log.log;; \
	esac; \
	case $$testname in \
	    flash|hub|hubplug|hubcycle|hubrw|hubfail|replug) \
	        grep -q '^umass0: ARES USB FLASH' $$log.log; \
	        grep -q '^umass: /hw/disk/usb0 /hw/rdisk/usb0 sectors=8192 bytes=512' $$log.log;; \
	    *) if grep -Eq 'usb0: mass storage|^umass' $$log.log; then exit 1; fi;; \
	esac; \
	echo "PASS ares usbmode=$$role $(@:usbh-%=%)"

# Transfer a binary over loopback on both read-only and writable EFS.
.PHONY: ftp
ftp: $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS)
	@set -eu; umask 077; test -s "$(ARES_MULTI)"; \
	tmp=$$(mktemp -d $(B)/ftp.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	$(B)/pack $(EFS) "$$tmp/cart.bin"; \
	for phase in ro rw; do \
	    log=$(dir $(EFS))ftp-$$phase; \
	    $(LOGIN_ENV) IP64_INITSTATE= IP64_ROMFS=$$phase IP64_FTP=1 IP64_FLASH_OUT="$$tmp/result.bin" \
	        $(B)/ip64 "$(PIF)" $(ROM).z64 "$$tmp/cart.bin" $(DEV_MODE) $(PI_CYCLES) \
	        >$$log.log 2>$$log.trace || { tail -12 $$log.log; tail -3 $$log.trace; exit 1; }; \
	    grep -q '^230 User user logged in' $$log.log; grep -q '^257 "/usr/people/user"' $$log.log; \
	    test "$$(grep -c '^226 Transfer complete' $$log.log)" -eq 3; grep -q '^250 DELE' $$log.log; \
	    grep -q '^227 Entering Passive Mode' $$log.log; \
	    grep -q '^-rw.* user .* test.bin' $$log.log; grep '^FTP-OK' $$log.log; \
	    grep '^FILES-48' $$log.log; grep '^INODES-OK' $$log.log; \
	    awk '/^IP64 \/var EFS limit=128 / { expected=70 } /^IP64 \/var EFS limit=512 / { expected=186 } \
	        /^IP64 \/var EFS limit=1024 / { expected=338 } \
	        $$1=="/hw/disk/var" { if (expected && $$7+$$8 != expected) exit 1; used[++n]=$$7 } \
	        END { if (n!=3 || used[2]<used[1]+49 || used[3]>=used[2]-47) exit 1 }' $$log.log; \
	    grep -q '^drwx------ .* user .* users .* \.' $$log.log; grep -q '^drwx------ .* root .* root .* /root' $$log.log; \
	    grep '^USER-HOME' $$log.log; grep '^ROOT-HOME' $$log.log; \
	    grep -q '^tcp:' $$log.log; grep -q '^lo0 ' $$log.log; grep -q '^Routing tables' $$log.log; \
	    grep -Eq '^tcp .*\*\.21 .*LISTEN' $$log.log; grep '^NETSTAT-OK' $$log.log; \
	    test "$$(grep -Ec ' up( [0-9]+ mins?,)? +1 user, +load average: [0-9]+\.[0-9]+,' $$log.log)" -eq 2; \
	    grep -q '^user .* d1 ' $$log.log; grep -q '^user .* ttyd1 ' $$log.log; \
	    if test $$phase = rw; then grep '^IP64 halted' $$log.log; \
	    else grep '^ARES-DONE' $$log.log; grep -qx 'NOR erase=0 program=0' $$log.trace; fi; \
	done; echo 'PASS $(EFS) FTP, home directories, uptime and /var'

# Never exercise passwd on the private cartridge. Persist only the disposable
# NOR copy, and check a new login after booting that copy read-only.
.PHONY: commands
commands: $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS)
	@set -eu; umask 077; test -s "$(ARES_MULTI)"; \
	tmp=$$(mktemp -d $(B)/commands.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	$(B)/pack $(EFS) "$$tmp/rw.bin"; \
	for phase in rw ro; do \
	    log=$(dir $(EFS))commands-$$phase; \
	    $(LOGIN_ENV) IP64_INITSTATE= IP64_ROMFS=$$phase IP64_FLASH_OUT="$$tmp/ro.bin" \
	        $(B)/ip64 "$(PIF)" $(ROM).z64 "$$tmp/$$phase.bin" $(DEV_MODE) $(PI_CYCLES) \
	        >$$log.log 2>$$log.trace || { tail -12 $$log.log; tail -3 $$log.trace; exit 1; }; \
	    if grep -E '^COMMAND-FAILED|^PANIC:|^UX:.*ERROR:' $$log.log; then exit 1; fi; \
	    grep -q '^user[[:space:]]*$$' $$log.log; \
	    awk -v mode=$$phase '$$2 == "/" { roots++; if ($$3 != "efs" || $$4 != mode) bad=1 } \
	        END { exit (roots != 1 || bad) }' $$log.log; \
	    if test $$phase = rw; then \
	        grep -q '^drwxrwxrwt .* /var/tmp' $$log.log; grep -q '^/usr/bsd/which' $$log.log; \
	        grep -q '^1 A' $$log.log; grep -q '^2 B' $$log.log; grep -q '^1 C' $$log.log; \
	        grep -q '^\./sorted' $$log.log; grep '^VI-OK' $$log.log; \
	        grep '^PASSWORD-CHANGED' $$log.log; grep '^COMMANDS-OK' $$log.log; \
	        grep -Eq '^[[:space:]]*inetd[[:space:]]+on[[:space:]]*$$' $$log.log; \
	        grep -Eq '^[[:space:]]*[0-9]+ .*inetd[[:space:]]*$$' $$log.log; \
	        grep '^FLAGS-OFF-1' $$log.log; \
	        grep '^IP64 halted' $$log.log; \
	    else \
	        grep -q '^READONLY-OK' $$log.log; \
	        grep -Eq '^[[:space:]]*inetd[[:space:]]+off[[:space:]]*$$' $$log.log; \
	        if grep -Eq '^[[:space:]]*[0-9]+ .*inetd[[:space:]]*$$' $$log.log; then exit 1; fi; \
	        grep -Eq '^[[:space:]]*[0-9]+ .*syslogd[[:space:]]*$$' $$log.log; \
	        grep '^FLAGS-RESTORED-1' $$log.log; grep '^FLAGS-READONLY-2' $$log.log; \
	        if test "$(CART_USB)" = 1; then grep -q '^DHCPACK ' $$log.log; fi; \
	        grep '^ARES-DONE' $$log.log; grep -qx 'NOR erase=0 program=0' $$log.trace; \
	    fi; \
	done; echo 'PASS $(EFS) console commands, passwd, login and chkconfig after restart'

# The first boot also moves the pad, mouse and keyboard to different
# connectors and unplugs them. Compare the complete list to catch stale IDs.
define check_inventory
	grep -q '^Reality Co-Processor: RSP 2, RDP 2, RAMBUS 1, I/O 2' $$log.log; \
	grep -q '^N64cart v3 on PI bus, firmware 42444 bytes' $$log.log; \
	grep -q '^N64cart capabilities: SRAM' $$log.log; \
	grep -q '^N64cart flash: 128 Mbytes' $$log.log; \
	grep -q '^N64cart UART: ttyd1, $(if $(filter M,$(DEV_MODE)),polling,IRQ), TX buffer' $$log.log; \
	test "$$(grep -c '^N64cart USB Ethernet: usbn0, CDC ECM' $$log.log)" = $(if $(filter U,$(DEV_MODE)),1,0); \
	grep -q '^N64 framebuffer: 320x240, 16 bits per pixel, tport' $$log.log; \
	grep -q '^N64 Video Interface (VI): NTSC' $$log.log; \
	grep -q '^N64 Audio Interface (AI)' $$log.log; \
	grep -q '^N64 Peripheral Interface (PI)' $$log.log; \
	grep -q '^N64 Serial Interface (SI): 4 Joybus ports' $$log.log; \
	grep -q '^RAM disk: /hw/disk/var,' $$log.log; \
	printf '%s\n' 'Joybus port 1: Nintendo 64 controller (/hw/joypad0)' \
	    'Joybus port 2: Nintendo 64 mouse (/hw/mouse1)' \
	    'Joybus port 4: Randnet-compatible keyboard (/hw/kbd3)' >"$$tmp/expected"; \
	if test -z "$$state"; then \
	    printf '%s\n' 'Joybus port 1: Nintendo 64 mouse (/hw/mouse0)' \
	        'Joybus port 2: Randnet-compatible keyboard (/hw/kbd1)' \
	        'Joybus port 3: Nintendo 64 controller (/hw/joypad2)' >>"$$tmp/expected"; \
	    grep -q '^JOYBUS-EMPTY-1' $$log.log; \
	fi; \
	grep '^Joybus port ' $$log.log | tr -d '\r' | diff -u "$$tmp/expected" -
endef

# Pack once. Only the manager's initstate setting changes across boots.
.PHONY: initstate
initstate: $(B)/ip64 $(B)/pack $(ROM).z64 $(EFS)
	@set -eu; umask 077; test -s "$(ARES_MULTI)"; \
	tmp=$$(mktemp -d $(B)/levels.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	$(B)/pack $(EFS) "$$tmp/flash.bin"; \
	for state in '' s 2; do \
	    log=$(B)/$(ARES_IMAGE)-initstate-$${state:-default}; \
	    $(LOGIN_ENV) IP64_INITSTATE="$$state" $(B)/ip64 "$(PIF)" $(ROM).z64 \
	        "$$tmp/flash.bin" $(DEV_MODE) $(PI_CYCLES) >$$log.log 2>$$log.trace; \
	    grep -q '^ARES-DONE' $$log.log; \
	    grep -q '^/hw/disk/root / efs ro ' $$log.log; \
	    grep -q '^/hw/disk/var /var efs rw,' $$log.log; \
	    grep -Eq '^/hw/disk/root +efs +[1-9][0-9]* .* /[[:space:]]*$$' $$log.log; \
	    grep -Eq '^/hw/disk/var +efs +[1-9][0-9]* .* /var[[:space:]]*$$' $$log.log; \
	    grep -Eq '^romfs +romfs +[1-9][0-9]* .* /romfs[[:space:]]*$$' $$log.log; \
	    grep -Eq '^[1-9][0-9]*[[:space:]]+/sbin[[:space:]]*$$' $$log.log; \
	    grep -q '^CPU: NEC VR4300 Processor Chip' $$log.log; \
	    grep -q '^FPU: NEC VR4300 Floating Point Coprocessor' $$log.log; \
	    grep -q '^Main memory size: 8 Mbytes' $$log.log; \
	    $(check_inventory); \
	    grep -Eq '^IRIX [^ ]+ 6\.5-IP64_O32 IP64 +load averages:' $$log.log; \
	    grep -Eq '^Memory: [1-8][0-9]{3}K max, .*K avail, .*K free' $$log.log; \
	    grep -Eq ' run/0 .* top[[:space:]]*$$' $$log.log; \
	    if test -n "$$state"; then grep -q "^IP64 SRAM initstate=$$state" $$log.log; \
	    elif grep -q '^IP64 SRAM initstate=' $$log.log; then exit 1; fi; \
	    if test "$$state" = s; then \
	        grep -q '^Entering Single User Mode' $$log.log; \
	        if grep -Eq 'console login:|/sbin/getty|/usr/etc/(syslogd|proclaim|inetd)' $$log.log; then exit 1; fi; \
	    else \
	        grep -q '^IRIS console login: root' $$log.log; \
	        grep -q '/sbin/getty tport' $$log.log; \
	        grep -q '/usr/etc/syslogd' $$log.log; \
	    fi; \
	    echo "PASS $(EFS) initstate=$${state:-default}"; \
	done

RSS_RUNS := rss-ido71 rss-mipspro73
ARES_ROOTRW ?= 0
.PHONY: development $(RSS_RUNS)
$(RSS_RUNS): DEV = out/dev/rss/$(CC_SAMPLE)/$(@:rss-%=%)
$(RSS_RUNS): rss-%: $(B)/cc-rss out/dev/rss/$(CC_SAMPLE)/%/test.efs
development: $(B)/ip64 $(DEV)/test.efs
development $(RSS_RUNS): $(B)/pack $(ROM).z64 $(ROM).elf $(if $(filter 1,$(ARES_ROOTRW)),$(EFSCAT))
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(DEV)/run.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	if test -n "$(RSS_LAYOUT)"; then \
	    unset IP64_CC_VERSION; \
	    $(EFSCAT) $(DEV)/test.efs /sdk/$(CC_SAMPLE).c | cmp - orig/eoe/cmd/$(CC_SAMPLE)/$(CC_SAMPLE).c; \
	    IP64_KPTBL=$$("$(N64_INST)/bin/mips64-elf-nm" $(ROM).elf | awk '$$3 == "kptbl" {print $$1}'); \
	    export IP64_KPTBL; \
	elif test "$(COMPILER)" = mipspro73; then export IP64_CC_VERSION=1; fi; \
	$(B)/pack $(DEV)/test.efs "$$tmp/flash.bin"; \
	mem=$$("$(N64_INST)/bin/mips64-elf-objdump" -t --disassemble=global_freemem_calculate $(ROM).elf | \
	    awk '$$NF == "Nodepdaindr" { node=$$1 } $$NF == "ip64_var_pages" { pages=$$1 } \
	        $$NF == "ip64_zstats" { zram=$$1 } \
	        $$3=="lw" && $$4 ~ /,[0-9]+\([a-z][0-9]\)/ { split($$4,a,/[,()]/); offset=a[2]; loads++ } \
	        END { if (!node || !pages || !offset || loads!=1) exit 1; print node,offset,pages,zram }'); \
	log=$(DEV)/$(if $(RSS_LAYOUT),$(if $(filter s S,$(ARES_INITSTATE)),single,multi),build); \
	case "$(DEV_CHECK)" in \
	    irix|libm) log=$(DEV)/$(DEV_CHECK); export IP64_DEV_CHECK="$(DEV_CHECK)";; \
	    '') unset IP64_DEV_CHECK;; \
	    *) echo 'Expected DEV_CHECK=irix or libm' >&2; exit 1;; \
	esac; \
	echo "Booting $(ROM).z64 with $(DEV)/test.efs, log=$$log.log"; \
	case "$(ARES_ROOTRW)" in \
	    0) unset IP64_ROMFS IP64_FLASH_OUT;; \
	    1) export IP64_ROMFS=rw IP64_FLASH_OUT="$$tmp/after.bin";; \
	    *) echo 'Expected ARES_ROOTRW=0 or 1' >&2; exit 1;; \
	esac; \
	$(LOGIN_ENV) IP64_INITSTATE="$(ARES_INITSTATE)" \
	IP64_BUILD_MEMORY="$$mem" IP64_SDK="$$tmp" \
	    $(B)/$(if $(RSS_LAYOUT),cc-rss,ip64) "$(PIF)" $(ROM).z64 "$$tmp/flash.bin" $(DEV_MODE) $(PI_CYCLES) \
	    >$$log.log 2>$$log.trace || { tail -15 $$log.log; tail -5 $$log.trace; exit 1; }; \
	grep '^RDRAM end=00800000 ' $$log.log; \
	if test "$(ARES_ROOTRW)" = 1; then \
	    grep '^EFS root mounted read-write ' $$log.log; grep '^IP64 halted' $$log.log; \
	    grep '^NOR erase=' $$log.trace; \
	    $(B)/pack --extract "$$tmp/after.bin" romfs://irix.efs > "$$tmp/after.efs"; \
	    $(EFSCAT) --space "$$tmp/after.efs"; \
	fi; \
	grep '^IP64 /var EFS limit=$(DEV_VAR_KB) KiB allocated=2 pages' $$log.log; \
	grep '^Sampled minimum free ' $$log.trace; \
	if grep -E 'Swap (in|out) failed on logical swap|PANIC:' $$log.log; then exit 1; fi; \
	if grep -q '^ZRAM ' $$log.trace; then \
	    grep '^IP64 zram swap=.* allocated=0 pages' $$log.log; \
	    grep '^ZRAM .* failures=0 ' $$log.trace; \
	fi; \
	grep '^ARES-DONE' $$log.log; \
	if test "$(DEV_CHECK)" = libm; then \
	    grep '^IP64 nawk math OK' $$log.log; \
	    grep '^IP64 o32 tools OK' $$log.log; \
	    grep -E '^IP64 libm checks=[1-9][0-9]* failures=0[[:space:]]*$$' $$log.log; \
	    echo "PASS $(DEV) native IDO math and nawk"; exit 0; \
	fi; \
	if test -n "$(RSS_LAYOUT)"; then \
	    if test "$(CC_SAMPLE)" = deroff; then \
	        for word in IRIX compiler test; do grep -Eq "^$$word[[:space:]]*$$" $$log.log; done; \
	    else grep -Eq '^RSS     OK[[:space:]]*$$' $$log.log; fi; \
	    grep '^CC ' $$log.trace; \
	    echo "PASS $(DEV) compiler RSS"; exit 0; \
	fi; \
	if test "$(COMPILER)" = mipspro73; then \
	    grep -E '^MIPSpro Compilers: Version 7\.30([[:space:]]|$$)' $$log.log; \
	    grep -Eq '^SYSINFO-0[[:space:]]*$$' $$log.log; \
	    if test "$(MIPSPRO_LMUTIL)" = 1; then \
	        grep -E '^The FLEXlm host ID of this machine is "0"[[:space:]]*$$' $$log.log; \
	    fi; \
	fi; \
	if test "$(ZRAM_TEST)" = 1; then \
	    grep '^ZRAM-OK' $$log.log; \
	    grep -Eq '^ZRAM .* writes=[1-9][0-9]* reads=[1-9][0-9]* frees=[1-9][0-9]* failures=0 ' $$log.trace; \
	    echo 'PASS compressed swap page-out, readback and release'; \
	elif test "$(WITH_N64)" = 1 && test "$(DEV_CHECK)" != irix; then \
	    if test "$(IRIX65)" = 1; then \
	        grep '^IP64 inspect IRIX IP64 pid=1 name=init ' $$log.log; \
	        grep -E '^I +dev\.sw\.lib +[1-9][0-9]* +Development Libraries' $$log.log; \
	    fi; \
	    grep -E '^I +dev +[^ ]+ +Development System, $(DEV_PRODUCT)([[:space:]]|$$)' $$log.log; \
	    if grep 'showprods:' $$log.log; then exit 1; fi; \
	    for demo in bars tiles; do \
	        $(B)/ip64 "$(PIF)" "$$tmp/$$demo.z64" --demo $$demo "$$tmp/$$demo.png"; \
	    done; \
	    $(B)/ip64 "$(PIF)" "$$tmp/onetri.z64" --demo onetri; \
	    mv "$$tmp"/*.png "$$tmp"/*.z64 $(DEV)/; \
	else \
	    set -- 0 1 2; \
	    if test "$(DEV_CHECK)" = irix; then \
	        set -- "$$@" 3; \
	        grep '^altone played 44100 frames' $$log.log; \
	        for pass in ujoin usplit; do grep -q "^/usr/lib/$$pass -v " $$log.log; done; \
	        for pass in umerge uopt; do grep -q "^/usr/lib/$$pass .* -O3 " $$log.log; done; \
	    fi; \
	    for opt do grep "^IRIX BUILD -O$$opt" $$log.log; done; \
	    test "$$(grep -c '^IRIX processor R4300 ' $$log.log)" = "$$#"; \
	    test "$$(grep -c '^Hello from IRIX, int 4, pointer 4' $$log.log)" = "$$#"; \
	    grep '^IRIX ECHO OK' $$log.log; \
	    echo "PASS IRIX $(if $(filter 1,$(IRIX65)),6.5,6.2) native o32 compilation, linking and execution"; \
	fi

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

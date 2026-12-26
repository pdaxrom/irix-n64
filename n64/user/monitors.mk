# Use the IP64 processor ID table and the SGI 6.5 procfs and sysget ABIs.
.PHONY: monitors
monitors: $(MONITORS)

HINV := $(D)/hinv-src
$(HINV)/sys/sbd.h: $(K)/sys/sbd.h n64/ip64/platform.patch
	mkdir -p $(@D)
	install -m 644 $< $@
	git apply -p3 --directory=$(HINV) --include="$@" n64/ip64/platform.patch
	grep -q C0_IMP_R4300 $@

$(HINV)/hinv.c: orig/irix/cmd/hinv/hinv.c n64/user/hinv.patch
	mkdir -p $(@D)
	install -m 644 $< $@
	git apply --directory=$(HINV) --whitespace=error n64/user/hinv.patch

$(D)/hinv.o: $(HINV)/hinv.c $(HINV)/sys/sbd.h n64/ip64/ip64invent.h n64/ip64/cart.h out/input/.stage
$(D)/hinv.o: EXTRA := -I$(HINV) -In64/ip64 -In64/user -Iout/input -Olimit 1600
$(D)/hinv.o $(D)/lsusb.o: n64/user/usbinfo.h n64/ip64/ip64invent.h
$(D)/lsusb.o: n64/user/lsusb.c
$(D)/lsusb.o: EXTRA := -In64/ip64
$(D)/lsusb.elf: $(D)/lsusb.o
$(D)/devname.o: $(LIBC)/src/gen/devname.c $(LIBC)/inc/synonyms.h
$(D)/devname.o: EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
$(D)/aiinfo.o: n64/user/aiinfo.c n64/ip64/include/sys/hdsp.h n64/ip64/include/dmedia/audio.h
$(D)/aiinfo.o: EXTRA := -In64/ip64/include
$(D)/hinv.elf: $(D)/hinv.o $(D)/aiinfo.o

# Follow Makefile.sgi. The 6.5 backend uses sysget instead of /dev/kmem.
TOP_SRC := orig/eoe/cmd/top/top-3.4
TOP_DIR := $(D)/top-src
TOP_FILES := top.c commands.c display.c screen.c username.c utils.c version.c getopt.c
TOP_OBJ := $(addprefix $(TOP_DIR)/,$(TOP_FILES:.c=.o) machine.o)
$(TOP_DIR)/.stage: $(addprefix $(TOP_SRC)/,$(TOP_FILES) machine/m_irix.c sigconv.awk) \
    $(wildcard $(TOP_SRC)/*.h) $(K)/sys/signal.h n64/user/top.patch n64/user/monitors.mk
	mkdir -p $(TOP_DIR)
	install -m 644 $(addprefix $(TOP_SRC)/,$(TOP_FILES)) $(TOP_SRC)/*.h $(TOP_DIR)/
	install -m 644 $(TOP_SRC)/machine/m_irix.c $(TOP_DIR)/machine.c
	git apply --directory=$(TOP_DIR) --whitespace=error n64/user/top.patch
	awk -f $(TOP_SRC)/sigconv.awk $(K)/sys/signal.h > $(TOP_DIR)/sigdesc.h
	touch $@

# The image has two accounts. Keep the username cache small.
$(TOP_OBJ): $(TOP_DIR)/.stage $(D)/compat/sys/procfs.h $(D)/compat/ctype.h $(RULES) $(ICC)
	$(ICC) -I$(D)/compat $(CF) -DHAVE_GETOPT -D_OLD_TERMIOS -D_BSD_SIGNALS -DORDER \
	    -DTable_size=31 -c $(@:.o=.c) -o $@
$(D)/sysget.o: $(LIBC)/src/sys/sysget.s orig/eoe/include/sys.s $(K)/sys/syscall.h \
    $(RULES) $(ICC) $(SDK)/62/.headers | $(D)
	$(ICC) -cckr $(CF) -c $< -o $@
$(D)/top.elf: $(TOP_OBJ)

$(D)/w.c: orig/eoe/cmd/bsd/w.c n64/user/w.patch | $(D)
	install -m 644 $< $@
	git apply --directory=$(D) --whitespace=error n64/user/w.patch
$(D)/w.o: $(D)/w.c $(D)/compat/sys/procfs.h
$(D)/w.elf: $(D)/w.o

$(D)/hinv.o $(D)/aiinfo.o $(D)/lsusb.o $(D)/devname.o $(D)/w.o: $(D)/compat/ctype.h $(RULES) n64/user/monitors.mk $(ICC)
	$(ICC) $(EXTRA) -I$(D)/compat $(CF) -c $(filter %.c,$^) -o $@

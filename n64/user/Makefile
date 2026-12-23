# Build IRIX utilities for the o32 images.
# Only the 6.2 SDK ships the nonshared o32 startup files and libc.a.
override IDO_HEADERS := 62
include n64/ido/tools.mk
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

N64_INST ?= $(HOME)/Library/n64-toolchain
M := $(N64_INST)/bin/mips64-elf-
D := out/ip64-user
PROCLAIM := out/proclaim-src
SRC := orig/eoe/cmd/bsd/route
LIBC := orig/irix/lib/libc
K := orig/irix/kern
LIB := $(D)/usr/lib/nonshared
RULES := n64/user/Makefile n64/ido/tools.mk
CF := -signed -nostdinc -I$(D) -I$(K)/bsd -I$(K) -Iorig/eoe/include -I$(SYSROOT) \
      -non_shared -mips2 -o32 -O2 -G 0
OBJS := $(addprefix $(D)/,route.o cap_acquire.o cap_posix.o sysctl.o)
CLIENT := $(addprefix $(D)/,dhclient.o funcs.o dhc0.o ui0.o bitswap.o)

.PHONY: all runtime route proclaim hostname syslogd terminals process-tools mac-runtime
REBSD ?= $(HOME)/Work/N64/retrobsd
TERMINALS := $(D)/getty $(D)/login $(D)/suattr $(D)/n64input
PROCESS := $(D)/ps $(D)/killall $(D)/mount
LOGGING := $(D)/syslogd $(D)/logger $(D)/mknod
PROGRAMS := $(D)/route $(D)/proclaim $(D)/hostname $(TERMINALS) $(PROCESS) $(LOGGING) $(D)/ntpdate
include n64/user/ntpdate/Makefile

terminals: $(TERMINALS)
process-tools: $(PROCESS) $(D)/kill $(D)/mntproc
hostname: $(D)/hostname
syslogd: $(LOGGING)
all: route proclaim
route: $(D)/route
proclaim: $(D)/proclaim
runtime: $(D)/.runtime

$(D):
	mkdir -p $@

# crt1.o is a hard link to acrt1.o in the archive.
$(D)/.runtime: $(SDK)/$(IDO_HEADERS)/.headers $(RULES) | $(D)
	tar -xf $(SDK)/$(ARCHIVE) -C $(D) $(addprefix usr/lib/nonshared/,acrt1.o crt1.o crtn.o libc.a libPW.a libgen.a)
	touch $@

# Generate the table included by route.c in the order of SGI's keywords file.
$(D)/keywords.h: $(SRC)/keywords $(RULES) | $(D)
	LC_ALL=C awk 'NF && !/^#/ { printf "#define K_%s %d\n{\"%s\", K_%s},\n", \
	    toupper($$1), ++i, $$1, toupper($$1) }' $< > $@

$(D)/route.o: $(SRC)/route.c $(D)/keywords.h
$(D)/sysctl.o: $(LIBC)/src/net/sysctl.c
$(D)/cap_acquire.o: $(LIBC)/src/mls/cap_acquire.c
$(D)/cap_posix.o: $(LIBC)/src/mls/cap_posix.c
$(filter-out $(D)/route.o,$(OBJS)): EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
$(filter-out $(D)/route.o,$(OBJS)): $(LIBC)/inc/synonyms.h
$(OBJS): $(RULES) $(SDK)/$(IDO_HEADERS)/.headers $(ICC) orig/eoe/include/cap_net.h \
         $(K)/sys/capability.h $(K)/bsd/sys/socket.h $(K)/bsd/net/route.h | $(D)
	$(ICC) $(CF) $(EXTRA) -c $(filter %.c,$^) -o $@

# Proclaim uses the installed o32 C library headers (including ctype.h).
$(CLIENT): $(D)/%.o: $(PROCLAIM)/%.c $(PROCLAIM)/.stage $(RULES) $(ICC) $(SDK)/62/.headers | $(D)
	$(ICC) -nostdinc -I$(SYSROOT) -non_shared -mips2 -o32 -O2 -G 0 -c $< -o $@

# Use the 6.5 termio and capability headers with the 6.2 ctype ABI.
$(D)/compat/ctype.h: $(SDK)/62/.headers
	mkdir -p $(@D)
	cp $(SYSROOT)/ctype.h $@

$(D)/login.c: orig/eoe/cmd/login/login.c n64/user/login.patch | $(D)
	cp $< $@
	git apply --directory=$(D) --whitespace=error n64/user/login.patch

$(D)/suattr.c: orig/eoe/cmd/suattr/suattr.c n64/user/suattr.patch | $(D)
	cp $< $@
	git apply --directory=$(D) --whitespace=error n64/user/suattr.patch

$(D)/suattr.o: $(D)/suattr.c
$(D)/suattr.o: EXTRA := -DIP64
$(D)/getty.o: orig/eoe/cmd/getty/getty.c
$(D)/login.o: $(D)/login.c
$(D)/login.o: EXTRA := -DEXECSH -DIP64
$(D)/ia.o: orig/eoe/lib/libiaf/src/ia.c
$(D)/deflt.o: orig/eoe/lib/libcmd/src/deflt.c
$(D)/cap_env.o: $(LIBC)/src/mls/cap_env.c
$(D)/cap_env.o: EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
$(D)/n64input.o: $(REBSD)/src/cmd/n64input/n64input.c out/input/.stage
$(D)/n64input.o: EXTRA := -Iout/input

# SGI installs the kernel's procfs ABI under both include paths.
$(D)/compat/sys/procfs.h $(D)/compat/procfs/procfs.h: $(K)/fs/procfs/procfs.h
	mkdir -p $(@D)
	install -m 644 $< $@
$(D)/ps.o: orig/eoe/cmd/ps/ps.c $(D)/compat/sys/procfs.h
$(D)/ps.o: EXTRA := -D_KMEMUSER -D_SHAREII -DUNS
$(D)/killall.o: orig/eoe/cmd/killall/killall.c $(D)/compat/procfs/procfs.h
$(D)/mount.o: n64/user/mount.c
$(D)/hostname.o: orig/eoe/cmd/bsd/hostname.c
$(D)/syslogd.o: orig/eoe/cmd/bsd/syslogd.c
$(D)/logger.o: orig/eoe/cmd/bsd/logger.c

# mknod includes the generated message catalog header via ../messages.
$(D)/messages/uxsgicore/uxsgicore.h: $(SDK)/62/.headers
	mkdir -p $(@D)
	install -m 644 $(SYSROOT)/msgs/uxsgicore.h $@
$(D)/mknod.o: orig/eoe/cmd/mknod/mknod.c $(D)/messages/uxsgicore/uxsgicore.h

$(D)/kill: orig/eoe/cmd/kill/kill.sh | $(D)
	install -m 755 $< $@
$(D)/mntproc: orig/eoe/cmd/initpkg/mntproc.sh | $(D)
	install -m 755 $< $@

# ps and syslogd share the MAC label routines from the 6.5 C library.
MAC := $(addprefix $(D)/,mac_posix.o mac_label.o mac_util.o)
mac-runtime: $(MAC)
$(D)/mac_util.c: $(LIBC)/src/mls/mac_util.c n64/user/mac_util.patch | $(D)
	install -m 644 $< $@
	git apply --directory=$(D) --whitespace=error n64/user/mac_util.patch
$(D)/mac_util.o: $(D)/mac_util.c
$(D)/mac_label.o: $(LIBC)/src/mls/mac_label.c
$(D)/mac_posix.o: $(LIBC)/src/mls/mac_posix.c
$(D)/mac_dup.o: $(LIBC)/src/mls/mac_dup.c
$(MAC) $(D)/mac_dup.o: EXTRA := -D_SGI_COMPILING_LIBC -DIP64 -I$(LIBC)/inc -I$(LIBC)/src/mls
$(MAC) $(D)/mac_dup.o: $(LIBC)/inc/synonyms.h $(LIBC)/src/mls/mac_util.h

# syslogd calls tsix_on(), which is missing from the 6.2 static runtime.
T6 := $(D)/sesmgr_t6net.o $(D)/sesmgr_t6api.o
T6_HEADERS := $(addprefix $(D)/compat/sys/,sesmgr.h t6api_private.h t6attrs.h t6rhdb.h)
$(T6_HEADERS): $(D)/compat/sys/%.h: $(K)/bsd/sesmgr/%.h
	mkdir -p $(@D)
	install -m 644 $< $@
$(T6): $(D)/%.o: $(LIBC)/src/sesmgr/%.c $(T6_HEADERS) $(LIBC)/inc/synonyms.h
$(T6): EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
# The original syscall macros paste tokens using traditional cpp comments.
$(D)/sgi_sesmgr.o: $(LIBC)/src/sesmgr/sgi_sesmgr.s orig/eoe/include/sys.s $(K)/sys/syscall.h \
    $(RULES) $(ICC) $(SDK)/62/.headers | $(D)
	$(ICC) -cckr $(CF) -c $< -o $@

$(addprefix $(D)/,getty.o login.o suattr.o ia.o deflt.o cap_env.o n64input.o ps.o killall.o \
    mount.o hostname.o syslogd.o logger.o mknod.o mac_dup.o) $(MAC) $(T6): \
    $(D)/compat/ctype.h $(RULES) $(ICC)
	$(ICC) -I$(D)/compat $(CF) $(EXTRA) -c $(filter %.c,$^) -o $@

$(D)/getty.elf: $(D)/getty.o $(D)/cap_acquire.o $(D)/cap_posix.o
$(D)/suattr.elf: $(addprefix $(D)/,suattr.o cap_env.o cap_acquire.o cap_posix.o)
$(D)/login.elf: $(addprefix $(D)/,login.o ia.o deflt.o cap_env.o cap_acquire.o cap_posix.o)
$(D)/login.elf: EXTRA_LIB := $(LIB)/libgen.a
$(D)/n64input.elf: $(D)/n64input.o
$(D)/ps.elf: $(D)/ps.o $(MAC)
$(D)/killall.elf: $(D)/killall.o
$(D)/mount.elf: $(D)/mount.o
$(D)/hostname.elf: $(D)/hostname.o
$(D)/logger.elf: $(D)/logger.o
$(D)/mknod.elf: $(D)/mknod.o
$(D)/syslogd.elf: $(D)/syslogd.o $(T6) $(D)/sgi_sesmgr.o $(D)/mac_dup.o $(MAC)
$(addsuffix .elf,$(PROCESS) $(D)/hostname $(D)/syslogd): $(D)/cap_acquire.o $(D)/cap_posix.o
$(D)/ps.elf $(D)/killall.elf: EXTRA_LIB := $(LIB)/libgen.a
$(D)/route.elf: $(OBJS)
$(D)/proclaim.elf: $(CLIENT)
$(addsuffix .elf,$(PROGRAMS)): $(D)/.runtime
	$(M)ld -EB -m elf32ebmip -static -e __start -o $@ $(LIB)/crt1.o $(filter %.o,$^) $(EXTRA_LIB) $(LIB)/libc.a $(LIB)/crtn.o

$(PROGRAMS): %: %.elf
	$(M)strip -o $@ $<
	$(M)readelf -hl $@ > $@.headers
	grep -q 'Class:.*ELF32' $@.headers
	grep -q 'Data:.*big endian' $@.headers
	grep -q 'Flags:.*mips2' $@.headers
	! grep -E 'INTERP|DYNAMIC' $@.headers

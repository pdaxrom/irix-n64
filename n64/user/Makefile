# Build IRIX utilities for the o32 images.
# The 6.5 SDK build passes its output directory after building crt and libc.
override IDO_HEADERS := $(if $(USER65),65,62)
include n64/ido/tools.mk
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

N64_INST ?= $(HOME)/Library/n64-toolchain
M := $(N64_INST)/bin/mips64-elf-
D := $(if $(USER65),$(USER65)/ip64-user,out/ip64-user)
PROCLAIM := out/proclaim-src
SRC := orig/eoe/cmd/bsd/route
LIBC := orig/irix/lib/libc
K := orig/irix/kern
RULES := n64/user/Makefile n64/ido/tools.mk
HEADERS := $(SDK)/$(IDO_HEADERS)/.headers
ifneq ($(USER65),)
LIB := $(USER65)/lib
LC := $(LIB)/libc.so.1
START := $(USER65)/crt
ABI := -KPIC -mips2 -o32 -O2 -G 0
MESSAGES := $(USER65)/include/msgs/uxsgicore.h
CTYPE := orig/eoe/include/ctype.h
include n64/dev/irix65/link.mk
else
LIB := $(D)/usr/lib/nonshared
ABI := -non_shared -mips2 -o32 -O2 -G 0
MESSAGES := $(SYSROOT)/msgs/uxsgicore.h
CTYPE := $(SYSROOT)/ctype.h
endif
CF := -signed -nostdinc -I$(D) $(if $(USER65),-I$(USER65)/include) -I$(K)/bsd -I$(K) -Iorig/eoe/include -I$(SYSROOT) \
      $(ABI)
OBJS := $(addprefix $(D)/,route.o cap_acquire.o cap_posix.o sysctl.o)
CLIENT := $(addprefix $(D)/,dhclient.o funcs.o dhc0.o ui0.o bitswap.o)

.PHONY: all runtime route proclaim hostname syslogd terminals process-tools mac-runtime
REBSD ?= $(HOME)/Work/N64/retrobsd
TERMINALS := $(D)/getty $(D)/login $(D)/su $(D)/suattr $(D)/n64input
PROCESS := $(D)/ps $(D)/killall $(D)/mount
MONITORS := $(D)/hinv $(D)/lsusb $(D)/top $(D)/w
LOGGING := $(D)/syslogd $(D)/logger $(D)/mknod
SERVERS := $(D)/inetd $(D)/telnetd
PROGRAMS := $(D)/route $(D)/proclaim $(D)/hostname $(TERMINALS) $(PROCESS) $(MONITORS) $(LOGGING) $(D)/ntpdate $(SERVERS)
include n64/user/ntpdate/Makefile
include n64/user/monitors.mk

# IP64 exports the live BSD kernel address table through sysmp. Build
# against the same IRIX 6.5 ifnet and TCP/IP statistics layouts.
.PHONY: netstat
netstat: $(D)/netstat
PROGRAMS += $(D)/netstat
NS := $(D)/netstat-src
NS_SRC := orig/irix/cmd/bsd/netstat
NS_FILES := host if inet main mbuf mroute ns route stream unix
NS_SYS := r4k r4kip19 tfp r10k
NS_CC = $(ICC) -D_BSD_TIME -I$(NS) -I$(D)/compat $(CF)
$(NS)/.stage: $(addprefix $(NS_SRC)/,$(addsuffix .c,$(NS_FILES)) system.c netstat.h cdisplay.h) \
    $(K)/os/vm/vnode_pcache.h $(K)/os/vm/pcache.h n64/user/netstat.patch
	mkdir -p $(NS)/ksys
	install -m 644 $(filter $(NS_SRC)/%,$^) $(NS)/
	cp $(filter $(K)/os/vm/%,$^) $(NS)/ksys/
	git apply --directory=$(NS) --whitespace=error n64/user/netstat.patch
	touch $@
$(addprefix $(NS)/,$(addsuffix .o,$(NS_FILES) $(NS_SYS))): $(NS)/%.o: $(NS)/.stage \
    $(K)/bsd/sys/tcpipstats.h $(K)/bsd/net/if.h $(D)/compat/ctype.h $(RULES) $(ICC)
	$(NS_CC) $(if $(filter $*,$(NS_SYS)),-DSYSTEM_$* -c $(NS)/system.c,-c $(NS)/$*.c) -o $@
$(D)/netstat.elf: $(addprefix $(NS)/,$(addsuffix .o,$(NS_FILES) $(NS_SYS)))

terminals: $(TERMINALS)
process-tools: $(PROCESS) $(D)/kill $(D)/mntproc
hostname: $(D)/hostname
syslogd: $(LOGGING)
.PHONY: inetd telnetd
inetd: $(D)/inetd
telnetd: $(D)/telnetd
all: route proclaim
route: $(D)/route
proclaim: $(D)/proclaim
.PHONY: multiuser
multiuser: $(PROGRAMS) $(D)/kill $(D)/mntproc

$(D):
	mkdir -p $@

ifeq ($(USER65),)
runtime: $(D)/.runtime
# crt1.o and libtermlib.a are hard links to acrt1.o and libcurses.a.
$(D)/.runtime: $(SDK)/$(IDO_HEADERS)/.headers $(RULES) | $(D)
	tar -xf $(SDK)/$(ARCHIVE) -C $(D) $(addprefix usr/lib/nonshared/,acrt1.o crt1.o crtn.o libc.a libPW.a libgen.a libcurses.a libtermlib.a)
	touch $@
endif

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
$(CLIENT): $(D)/%.o: $(PROCLAIM)/%.c $(PROCLAIM)/.stage $(RULES) $(ICC) $(HEADERS) | $(D)
	$(ICC) -nostdinc -I$(SYSROOT) $(ABI) -c $< -o $@

# Match the ctype ABI of the selected runtime.
$(D)/compat/ctype.h: $(HEADERS) $(RULES)
	mkdir -p $(@D)
	install -m 644 $(CTYPE) $@

$(D)/login.c: orig/eoe/cmd/login/login.c n64/user/login.patch | $(D)
	cp $< $@
	git apply --directory=$(D) --whitespace=error n64/user/login.patch

$(D)/suattr.c: orig/eoe/cmd/suattr/suattr.c n64/user/suattr.patch | $(D)
	cp $< $@
	git apply --directory=$(D) --whitespace=error n64/user/suattr.patch

$(D)/suattr.o: $(D)/suattr.c
$(D)/suattr.o: EXTRA := $(if $(USER65),,-DIP64)
$(D)/getty.o: orig/eoe/cmd/getty/getty.c
$(D)/su.o: orig/eoe/cmd/su/su.c
$(D)/login.o: $(D)/login.c
$(D)/login.o: EXTRA := -DEXECSH $(if $(USER65),-DIP64_LOGIN_ENV,-DIP64)
# login's setup_environ needs the 6.5 formatter missing from libc.a.
$(D)/snprintf.o: $(LIBC)/src/print/snprintf.c $(LIBC)/src/print/prt_extern.h $(LIBC)/inc/synonyms.h
$(D)/snprintf.o: EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
$(D)/ia.o: orig/eoe/lib/libiaf/src/ia.c
$(D)/deflt.o: orig/eoe/lib/libcmd/src/deflt.c
$(D)/cap_env.o: $(LIBC)/src/mls/cap_env.c
$(D)/cap_env.o: EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
$(D)/n64input.c: $(REBSD)/src/cmd/n64input/n64input.c n64/user/n64input.patch | $(D)
	install -m 644 $< $@
	git apply --directory=$(D) --whitespace=error n64/user/n64input.patch
$(D)/n64input.o: $(D)/n64input.c out/input/.stage
$(D)/n64input.o: EXTRA := -Iout/input -In64/ip64 -In64/user
$(D)/n64input.o $(D)/hinv.o: n64/user/hidinfo.h n64/ip64/ip64invent.h n64/ip64/include/sys/ip64hid.h

# SGI installs the kernel's procfs ABI under both include paths.
$(D)/compat/sys/procfs.h $(D)/compat/procfs/procfs.h: $(K)/fs/procfs/procfs.h
	mkdir -p $(@D)
	install -m 644 $< $@
$(D)/ps.o: orig/eoe/cmd/ps/ps.c $(D)/compat/sys/procfs.h
$(D)/ps.o: EXTRA := -D_KMEMUSER -D_SHAREII -DUNS
$(D)/killall.o: orig/eoe/cmd/killall/killall.c $(D)/compat/procfs/procfs.h
$(D)/mount.o: n64/user/mount.c n64/ip64/fatmount.h
ifeq ($(USER65),)
# The IRIX 6.2 nonshared archive lacks the public delmntent alias.
$(D)/mount.o: EXTRA := -Ddelmntent=_delmntent
endif
$(D)/hostname.o: orig/eoe/cmd/bsd/hostname.c
$(D)/syslogd.o: orig/eoe/cmd/bsd/syslogd.c
$(D)/logger.o: orig/eoe/cmd/bsd/logger.c

$(D)/inetd.o: orig/eoe/cmd/bsd/inetd.c
$(D)/inetd.o: EXTRA := -D_BSD_TIME
# Use SGI's normal PTY path. IP64 includes spty and does not load tsd.
TELNET_SRC := orig/eoe/cmd/bsd/telnetd
TELNET := $(addprefix $(D)/tn-,global.o slc.o setenv.o state.o sys_term.o telnetd.o termstat.o utility.o)
$(D)/telnetd.c: $(TELNET_SRC)/telnetd.c n64/user/telnetd.patch | $(D)
	cp $< $@
	git apply --directory=$(D) --whitespace=error n64/user/telnetd.patch
$(D)/tn-telnetd.o: $(D)/telnetd.c
$(filter-out $(D)/tn-telnetd.o,$(TELNET)): $(D)/tn-%.o: $(TELNET_SRC)/%.c
$(TELNET): $(wildcard $(TELNET_SRC)/*.h)
$(TELNET): EXTRA := -D_BSD_SIGNALS -DUSE_TERMIO -D_OLD_TERMIOS -DNO_GETTYTAB -DNO_SETSID -DNEED_GETTOS
$(D)/tn-telnetd.o: EXTRA += -I$(TELNET_SRC)

# mknod includes the generated message catalog header via ../messages.
$(D)/messages/uxsgicore/uxsgicore.h: $(HEADERS) $(if $(USER65),$(MESSAGES))
	mkdir -p $(@D)
	install -m 644 $(MESSAGES) $@
$(D)/mknod.o: orig/eoe/cmd/mknod/mknod.c $(D)/messages/uxsgicore/uxsgicore.h

$(D)/kill: orig/eoe/cmd/kill/kill.sh | $(D)
	install -m 755 $< $@
$(D)/mntproc: orig/eoe/cmd/initpkg/mntproc.sh | $(D)
	install -m 755 $< $@

# ps, syslogd and inetd use the MAC routines from the 6.5 C library.
MAC := $(addprefix $(D)/,mac_posix.o mac_label.o mac_util.o)
mac-runtime: $(MAC) $(D)/mac_dup.o $(D)/mac_cleared.o
$(D)/mac_util.c $(D)/mac_cleared.c: $(D)/%.c: $(LIBC)/src/mls/%.c n64/user/%.patch | $(D)
	install -m 644 $< $@
	git apply --directory=$(D) --whitespace=error n64/user/$*.patch
$(D)/mac_util.o: $(D)/mac_util.c
$(D)/mac_cleared.o: $(D)/mac_cleared.c
$(D)/mac_label.o: $(LIBC)/src/mls/mac_label.c
$(D)/mac_posix.o: $(LIBC)/src/mls/mac_posix.c
$(D)/mac_dup.o: $(LIBC)/src/mls/mac_dup.c
$(MAC) $(D)/mac_dup.o $(D)/mac_cleared.o: EXTRA := -D_SGI_COMPILING_LIBC -DIP64 -I$(LIBC)/inc -I$(LIBC)/src/mls
$(MAC) $(D)/mac_dup.o $(D)/mac_cleared.o: $(LIBC)/inc/synonyms.h $(LIBC)/src/mls/mac_util.h

# syslogd calls tsix_on(), which is missing from the 6.2 static runtime.
T6 := $(D)/sesmgr_t6net.o $(D)/sesmgr_t6api.o
T6_HEADERS := $(addprefix $(D)/compat/sys/,sesmgr.h t6api_private.h t6attrs.h t6rhdb.h)
$(T6_HEADERS): $(D)/compat/sys/%.h: $(K)/bsd/sesmgr/%.h
	mkdir -p $(@D)
	install -m 644 $< $@
$(D)/inetd.o: $(T6_HEADERS)
$(T6): $(D)/%.o: $(LIBC)/src/sesmgr/%.c $(T6_HEADERS) $(LIBC)/inc/synonyms.h
$(T6): EXTRA := -D_SGI_COMPILING_LIBC -I$(LIBC)/inc
# The original syscall macros paste tokens using traditional cpp comments.
$(D)/sgi_sesmgr.o: $(LIBC)/src/sesmgr/sgi_sesmgr.s orig/eoe/include/sys.s $(K)/sys/syscall.h \
    $(RULES) $(ICC) $(SDK)/62/.headers | $(D)
	$(ICC) -cckr $(CF) -c $< -o $@

$(addprefix $(D)/,getty.o login.o su.o snprintf.o suattr.o ia.o deflt.o cap_env.o n64input.o ps.o killall.o \
    mount.o hostname.o syslogd.o logger.o mknod.o mac_dup.o mac_cleared.o inetd.o) $(MAC) $(T6) $(TELNET): \
    $(D)/compat/ctype.h $(RULES) $(ICC)
	$(ICC) -I$(D)/compat $(CF) $(EXTRA) -c $(filter %.c,$^) -o $@

$(D)/getty.elf: $(D)/getty.o
$(D)/suattr.elf: $(D)/suattr.o
$(D)/login.elf: $(D)/login.o
$(D)/su.elf: $(D)/su.o
$(D)/n64input.elf: $(D)/n64input.o
$(D)/ps.elf: $(D)/ps.o
$(D)/killall.elf: $(D)/killall.o
$(D)/mount.elf: $(D)/mount.o
$(D)/hostname.elf: $(D)/hostname.o
$(D)/logger.elf: $(D)/logger.o
$(D)/mknod.elf: $(D)/mknod.o
$(D)/syslogd.elf: $(D)/syslogd.o
$(D)/inetd.elf: $(D)/inetd.o
$(D)/telnetd.elf: $(TELNET)
$(D)/route.elf: $(D)/route.o
$(D)/proclaim.elf: $(CLIENT)

ifneq ($(USER65),)
# libc supplies the MAC, capability, sysctl and session manager interfaces.
$(D)/login.elf $(D)/su.elf: $(USER65)/obj/libiaf/src/ia.o $(USER65)/obj/libcmd/src/deflt.o $(LIB)/libcrypt.so
$(D)/login.elf $(D)/su.elf $(D)/ps.elf $(D)/killall.elf: $(LIB)/libgen.so
$(D)/netstat.elf $(D)/top.elf $(D)/telnetd.elf: $(LIB)/libcurses.so
$(addsuffix .elf,$(PROGRAMS)): $(START)/crt1.o $(START)/crtn.o $(LC) n64/dev/irix65/start.ld n64/dev/irix65/link.mk
	$(call link_o32,$@)
else
$(D)/getty.elf: $(D)/cap_acquire.o $(D)/cap_posix.o
$(D)/suattr.elf: $(addprefix $(D)/,cap_env.o cap_acquire.o cap_posix.o)
$(D)/login.elf: $(D)/snprintf.o
$(D)/login.elf $(D)/su.elf: $(addprefix $(D)/,ia.o deflt.o cap_env.o cap_acquire.o cap_posix.o)
$(D)/su.elf: $(MAC) $(D)/mac_cleared.o $(D)/mac_dup.o
$(D)/ps.elf: $(MAC)
$(D)/inetd.elf: $(D)/mac_cleared.o
$(D)/syslogd.elf $(D)/inetd.elf: $(T6) $(D)/sgi_sesmgr.o $(D)/mac_dup.o $(MAC)
.PHONY: server-runtime
server-runtime: $(T6) $(D)/sgi_sesmgr.o
$(D)/telnetd.elf: EXTRA_LIB := $(LIB)/libtermlib.a
$(addsuffix .elf,$(PROCESS) $(D)/hostname $(D)/syslogd $(SERVERS)): $(D)/cap_acquire.o $(D)/cap_posix.o
$(D)/login.elf $(D)/su.elf $(D)/ps.elf $(D)/killall.elf: EXTRA_LIB := $(LIB)/libgen.a
$(D)/route.elf $(D)/netstat.elf: $(filter-out $(D)/route.o,$(OBJS))
$(D)/top.elf $(D)/netstat.elf: EXTRA_LIB := $(LIB)/libcurses.a
$(D)/hinv.elf: $(D)/devname.o
$(D)/top.elf $(D)/w.elf: $(D)/sysget.o
TEST_ONLY := $(D)/umass-test $(D)/volume-test
$(D)/volume-test.o: n64/tests/volumes.c n64/ip64/fatmount.h $(D)/compat/ctype.h $(ICC) $(HEADERS) $(RULES) | $(D)
	$(ICC) -I$(D)/compat $(CF) -c $< -o $@
$(D)/volume-test.elf: $(D)/volume-test.o $(D)/cap_acquire.o $(D)/cap_posix.o
$(D)/umass-test.o: n64/tests/umass.c $(ICC) $(HEADERS) $(RULES) | $(D)
	$(ICC) -nostdinc -I$(SYSROOT) $(ABI) -c $< -o $@
$(D)/umass-test.elf: $(D)/umass-test.o
$(addsuffix .elf,$(PROGRAMS) $(TEST_ONLY)): $(D)/.runtime
	$(M)ld -EB -m elf32ebmip -static -e __start -o $@ $(LIB)/crt1.o $(filter %.o,$^) $(EXTRA_LIB) $(LIB)/libc.a $(LIB)/crtn.o
endif

$(PROGRAMS) $(TEST_ONLY): %: %.elf
	$(M)strip -o $@ $<
	$(M)readelf -hl $@ > $@.headers
	grep -q 'Class:.*ELF32' $@.headers
	grep -q 'Data:.*big endian' $@.headers
	grep -q 'Flags:.*mips2' $@.headers
ifneq ($(USER65),)
	grep -Fq 'Requesting program interpreter: /lib/libc.so.1]' $@.headers
else
	! grep -E 'INTERP|DYNAMIC' $@.headers
endif

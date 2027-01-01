# Build IRIX utilities for the o32 images.
USER65 ?= out/dev/irix65
include n64/ido/tools.mk
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

M := $(N64_INST)/bin/mips64-elf-
D := $(USER65)/ip64-user
PROCLAIM := out/proclaim-src
SRC := orig/eoe/cmd/bsd/route
K := orig/irix/kern
RULES := n64/user/Makefile n64/ido/tools.mk
HEADERS := $(SDK)/$(IDO_HEADERS)/.headers
LIB := $(USER65)/lib
LC := $(LIB)/libc.so.1
START := $(USER65)/crt
ABI := -KPIC -mips2 -o32 -O2 -G 0
MESSAGES := $(USER65)/include/msgs/uxsgicore.h
CTYPE := orig/eoe/include/ctype.h
include n64/dev/irix65/link.mk
CF := -signed -nostdinc -I$(D) -I$(USER65)/include -I$(K)/bsd -I$(K) -Iorig/eoe/include -I$(SYSROOT) \
      $(ABI)
CLIENT := $(addprefix $(D)/,dhclient.o funcs.o dhc0.o ui0.o bitswap.o)

.PHONY: all route proclaim hostname syslogd terminals process-tools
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

# Generate the table included by route.c in the order of SGI's keywords file.
$(D)/keywords.h: $(SRC)/keywords $(RULES) | $(D)
	LC_ALL=C awk 'NF && !/^#/ { printf "#define K_%s %d\n{\"%s\", K_%s},\n", \
	    toupper($$1), ++i, $$1, toupper($$1) }' $< > $@

$(D)/route.o: $(SRC)/route.c $(D)/keywords.h
$(D)/route.o: $(RULES) $(HEADERS) $(ICC) orig/eoe/include/cap_net.h \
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
$(D)/getty.o: orig/eoe/cmd/getty/getty.c
$(D)/su.o: orig/eoe/cmd/su/su.c
$(D)/login.o: $(D)/login.c
$(D)/login.o: EXTRA := -DEXECSH -DIP64_LOGIN_ENV
$(D)/n64input.c: $(IP64_CMD_SRC)/n64input/n64input.c n64/user/n64input.patch n64/user/Makefile | $(D)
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
$(D)/messages/uxsgicore/uxsgicore.h: $(HEADERS) $(MESSAGES)
	mkdir -p $(@D)
	install -m 644 $(MESSAGES) $@
$(D)/mknod.o: orig/eoe/cmd/mknod/mknod.c $(D)/messages/uxsgicore/uxsgicore.h

$(D)/kill: orig/eoe/cmd/kill/kill.sh | $(D)
	install -m 755 $< $@
$(D)/mntproc: orig/eoe/cmd/initpkg/mntproc.sh | $(D)
	install -m 755 $< $@

T6_HEADERS := $(addprefix $(D)/compat/sys/,sesmgr.h t6api_private.h t6attrs.h t6rhdb.h)
$(T6_HEADERS): $(D)/compat/sys/%.h: $(K)/bsd/sesmgr/%.h
	mkdir -p $(@D)
	install -m 644 $< $@
$(D)/inetd.o: $(T6_HEADERS)

$(addprefix $(D)/,getty.o login.o su.o suattr.o n64input.o ps.o killall.o \
    mount.o hostname.o syslogd.o logger.o mknod.o inetd.o) $(TELNET): \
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

# libc supplies the MAC, capability, sysctl and session manager interfaces.
$(D)/login.elf $(D)/su.elf: $(USER65)/obj/libiaf/src/ia.o $(USER65)/obj/libcmd/src/deflt.o $(LIB)/libcrypt.so
$(D)/login.elf $(D)/su.elf $(D)/ps.elf $(D)/killall.elf: $(LIB)/libgen.so
$(D)/netstat.elf $(D)/top.elf $(D)/telnetd.elf: $(LIB)/libcurses.so
TEST_ONLY := $(D)/umass-test $(D)/volume-test
$(D)/volume-test.o: n64/tests/volumes.c n64/ip64/fatmount.h $(D)/compat/ctype.h $(ICC) $(HEADERS) $(RULES) | $(D)
	$(ICC) -I$(D)/compat $(CF) -c $< -o $@
$(D)/volume-test.elf: $(D)/volume-test.o
$(D)/umass-test.o: n64/tests/umass.c $(ICC) $(HEADERS) $(RULES) | $(D)
	$(ICC) -nostdinc -I$(SYSROOT) $(ABI) -c $< -o $@
$(D)/umass-test.elf: $(D)/umass-test.o
$(addsuffix .elf,$(PROGRAMS) $(TEST_ONLY)): $(START)/crt1.o $(START)/crtn.o $(LC) n64/dev/irix65/start.ld n64/dev/irix65/link.mk
	$(call link_o32,$@)

$(PROGRAMS) $(TEST_ONLY): %: %.elf
	$(M)strip -o $@ $<
	$(M)readelf -hl $@ > $@.headers
	grep -q 'Class:.*ELF32' $@.headers
	grep -q 'Data:.*big endian' $@.headers
	grep -q 'Flags:.*mips2' $@.headers
	grep -Fq 'Requesting program interpreter: /lib/libc.so.1]' $@.headers

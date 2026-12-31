# Host-only EFS tools. Always patch a private copy of the SGI sources.
EFS_DIR = $(OUT)/macos-efs
DHCP ?= $(if $(filter 0,$(ARES_DHCP) $(ARES_ROUTE)),0,1)
NET_INIT = n64/efs/inittab.$(if $(filter 0,$(DHCP)),static,net)
NET_CONFIG = n64/efs/netstart n64/efs/resolv.static n64/efs/netif.options
NET_TOOLS = out/ip64-user/route out/ip64-user/proclaim
EFS_SRC = $(EFS_DIR)/src
EFS_ORIG = orig/eoe/cmd/efs
EFS_LIB = $(addprefix efs_,aino.c bget.c bmap.c cksum.c enter.c extend.c iget.c iput.c mklost.c mknod.c write.c)
EFS_FILES = $(EFS_ORIG)/mkfs/mkfs.c $(addprefix $(EFS_ORIG)/lib/,efs.h $(EFS_LIB))
EFS_HEADERS = $(addprefix orig/irix/kern/fs/efs/,efs.h efs_fs.h efs_dir.h efs_ino.h efs_sb.h)
EFS_CFLAGS ?= -O2
EFS_CC = $(CC) -std=gnu11 -Wall -Wextra -Wno-parentheses $(EFS_CFLAGS) -I$(EFS_SRC) -In64/efs
EFS_COMMON = $(EFS_SRC)/.patched n64/efs/darwin.h n64/efs/disk.c
MKFS_EFS = $(EFS_DIR)/mkfs_efs
EFSCAT = $(EFS_DIR)/efscat

.PHONY: mkfs_efs efs-import efs-import-min ido-rootfs ido-net-rootfs ido-probe
mkfs_efs: $(MKFS_EFS) $(EFSCAT)

$(EFS_SRC)/.patched: n64/efs/darwin.patch n64/efs/host.mk $(EFS_FILES) $(EFS_HEADERS)
	mkdir -p $(EFS_SRC)/sys/fs
	cp $(EFS_FILES) $(EFS_SRC)/
	cp $(EFS_HEADERS) $(EFS_SRC)/sys/fs/
	chmod -R u+w $(EFS_SRC)
	git apply --directory=$(EFS_SRC) --whitespace=error $<
	touch $@

$(MKFS_EFS): n64/efs/image.c $(EFS_COMMON)
	$(EFS_CC) -o $@ $< n64/efs/disk.c $(addprefix $(EFS_SRC)/,mkfs.c $(EFS_LIB))

$(EFSCAT): n64/efs/efscat.c $(EFS_COMMON)
	$(EFS_CC) -o $@ $< n64/efs/disk.c $(EFS_SRC)/efs_cksum.c

# Import once from a saved EFS image. Destination names come exclusively
# from the local prototype. Each subsequent build reads just the source tree.
IRIX_ROOT ?= irix-root
EFS_PATHS = awk '$$2 ~ /^-/ && $$5 ~ /^\// {print substr($$5,2)}'
.PHONY: native-efs-import native-efs-import-min
efs-import: IMPORT_EFS ?= $(EFS_DIR)/net.efs
efs-import-min: IMPORT_EFS ?= $(EFS_DIR)/irix.efs
native-efs-import: IMPORT_EFS ?= $(OUT)/net.efs
native-efs-import-min: IMPORT_EFS ?= $(OUT)/irix.efs
efs-import native-efs-import: $(OUT)/net-root/root.proto
efs-import-min native-efs-import-min: n64/ip64/root.proto
efs-import efs-import-min native-efs-import native-efs-import-min: $(EFSCAT)
	@set -eu; umask 077; \
	test ! -e irix-root && test ! -L irix-root || { echo 'irix-root already exists' >&2; exit 1; }; \
	test -s "$(IMPORT_EFS)" || { echo 'Supply IMPORT_EFS=/path/to/an/existing/image (see n64/efs/README.md)' >&2; exit 1; }; \
	tmp=$$(mktemp -d $(EFS_DIR)/import.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	mkdir -p "$$tmp/etc" "$$tmp/lib" "$$tmp/sbin" "$$tmp/usr/etc"; \
	files=$$($(EFS_PATHS) $(filter %.proto,$^)); \
	for path in sbin/init $$files; do \
	    case "/$$path/" in */../*) exit 1;; esac; \
	    $(EFSCAT) "$(IMPORT_EFS)" "/$$path" > "$$tmp/$$path"; \
	done; \
	for p in sync sleep uadmin; do \
	    $(EFSCAT) "$(IMPORT_EFS)" /sbin/$$p > "$$tmp/sbin/$$p" 2>/dev/null || rm -f "$$tmp/sbin/$$p"; \
	done; \
	mv "$$tmp" irix-root; echo "Imported IRIX files from $(IMPORT_EFS) into irix-root/"

ido-rootfs: $(EFS_DIR)/irix.efs
ido-net-rootfs: $(EFS_DIR)/net.efs
ido-probe: $(EFS_DIR)/probe.efs

# Use the SGI services and their matching capability sets.
INET_CONFIG = $(addprefix $(OUT)/multi-root/,inetd.conf inetd.conf.sec services)
$(INET_CONFIG): $(OUT)/multi-root/%: orig/eoe/cmd/bsd/% n64/efs/host.mk
	mkdir -p $(@D)
	grep -E '^(ftp|ftp-data|telnet)[[:space:]]' $< > $@
	test "$$(wc -l < $@)" -eq $(if $(filter services,$*),3,2)

$(OUT)/multi-root/hosts: orig/eoe/cmd/bsd/hosts n64/efs/host.mk
	mkdir -p $(@D)
	grep '^127\.0\.0\.1[[:space:]]' $< > $@

# /var/config points at these persistent EFS files. A read-only root
# uses the build defaults until it is booted writable.
CHKCONFIG_FLAGS := network autoconfig_ipaddress inetd syslogd
CHKCONFIG_FILES := $(addprefix $(OUT)/multi-root/,$(addsuffix .flag,$(CHKCONFIG_FLAGS)))
ifneq ($(filter-out $(CHKCONFIG_FLAGS),$(CHKCONFIG_OFF)),)
$(error Unknown CHKCONFIG_OFF flag. Choose from $(CHKCONFIG_FLAGS))
endif
$(CHKCONFIG_FILES): $(OUT)/multi-root/%.flag: efs-force
	@mkdir -p $(@D)
	@echo $(if $(filter $*,$(CHKCONFIG_OFF)),off,on) > $@

$(OUT)/multi-root/sysetup: orig/eoe/cmd/initpkg/init.d/sysetup n64/efs/sysetup.patch
	mkdir -p $(@D)
	install -m 755 $< $@
	git apply --directory=$(@D) --whitespace=error n64/efs/sysetup.patch

MULTI_CONFIG = $(addprefix n64/efs/multi/,inittab passwd group profile syslog.conf network) $(INET_CONFIG) \
    $(OUT)/multi-root/hosts $(OUT)/multi-root/sysetup $(CHKCONFIG_FILES) \
    orig/eoe/cmd/bsd/ftpd/ftpusers \
    $(addprefix orig/eoe/cmd/adm/,capability gettydefs sys_id) \
    orig/eoe/cmd/login/login.dfl
include n64/efs/commands.mk
MONITOR_TERMS = $(addprefix usr/share/lib/terminfo/,v/vt100 x/xterm a/ansi d/dumb)
EOE_FILES = sbin/df usr/bin/du $(MONITOR_TERMS) $(CMD_FILES)
EOE_ROOT = $(IRIX_ROOT)
ifneq ($(words $(wildcard $(addprefix $(IRIX_ROOT)/,$(EOE_FILES)))),$(words $(EOE_FILES)))
EOE_ROOT = out/dev/tools
.PHONY: efs-eoe-files
efs-eoe-files:
	$(MAKE) -f n64/dev/host.mk eoe-files EOE_FILES="$(EOE_FILES)"
MULTI_INPUTS += efs-eoe-files
endif
TERMINFO_FILES = $(addprefix $(EOE_ROOT)/,$(MONITOR_TERMS))
MULTI_TOOLS = $(addprefix $(OUT)/ip64-user/,getty login su suattr n64input ps kill killall mount mntproc \
    hostname syslogd logger mknod ntpdate inetd telnetd hinv lsusb top w netstat) \
    $(EOE_ROOT)/sbin/df $(EOE_ROOT)/usr/bin/du
MULTI_GEOMETRY = 26624 256 1 32 511 1 1
MULTI_BYTES = $$(($(firstword $(MULTI_GEOMETRY)) * 512))
.PHONY: multi-rootfs
multi-rootfs: $(EFS_DIR)/multi.efs
	@echo 'Private local login passwords in $(EFS_DIR)/accounts/passwords'

$(OUT)/multi-root/root.proto: $(OUT)/net-root/root.proto n64/efs/multi.patch
	mkdir -p $(@D)
	cp $< $@
	git apply --directory=$(@D) --whitespace=error n64/efs/multi.patch

$(EFS_DIR)/mkaccounts: n64/efs/accounts.c n64/host.mk | $(MKFS_EFS)
	$(CC) -std=gnu11 -Wall -Wextra -O2 $< -o $@ $(CRYPT_LIBS)

# Keep credentials out of both the source tree and the cartridge kit.
# Use separate credentials for emulator tests.
$(EFS_DIR)/accounts/shadow $(EFS_DIR)/test-accounts/shadow: | $(EFS_DIR)/mkaccounts
	@set -eu; umask 077; test ! -e "$(@D)"; \
	tmp=$$(mktemp -d $(EFS_DIR)/users.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	(cd "$$tmp" && ../mkaccounts); mv "$$tmp" "$(@D)"

$(EFS_DIR)/multi.efs: $(EFS_DIR)/accounts/shadow
$(EFS_DIR)/multi-test.efs: $(EFS_DIR)/test-accounts/shadow
MULTI_IMAGES = $(EFS_DIR)/multi.efs $(EFS_DIR)/multi-test.efs
$(MULTI_IMAGES): EFS_GEOMETRY = $(MULTI_GEOMETRY)
MULTI_CONFIG_INPUTS = $(OUT)/multi-root/root.proto $(NET_CONFIG) $(MULTI_CONFIG)
MULTI_INPUTS += $(MULTI_CONFIG_INPUTS) \
    route proclaim terminals process-tools hostname syslogd ntpdate inetd telnetd monitors netstat
$(MULTI_IMAGES): $(MULTI_INPUTS) $(EFS_DIR)/init ido-kernel $(MULTI_INIT)

# Re-evaluate the prototype and file contents even when changing IRIX_ROOT
# or SOURCE_DATE_EPOCH. Publish only complete, changed files.
EFS_EPOCH = $(if $(SOURCE_DATE_EPOCH),$(SOURCE_DATE_EPOCH),946684800)
EFS_GEOMETRY = 8192 256 1 32 512 1 1
# Fit sixteen cylinder groups after the superblock and bitmap in 4 MiB.
NET_GEOMETRY = 8192 256 1 32 511 1 1
$(EFS_DIR)/net.efs: EFS_GEOMETRY = $(NET_GEOMETRY)
.PHONY: efs-force
efs-force:

$(EFS_DIR)/init: efs-force | $(MKFS_EFS)
	@test -f "$(IRIX_ROOT)/sbin/init" || { echo 'Set IRIX_ROOT or run make efs-import first (see n64/efs/README.md)' >&2; exit 1; }
	install -m 600 "$(IRIX_ROOT)/sbin/init" $@

$(EFS_DIR)/probe.efs: EFS_GEOMETRY = 2048 128 1 32 512 1 1
$(EFS_DIR)/probe.efs: n64/tests/efs.proto
$(EFS_DIR)/irix.efs: n64/ip64/root.proto $(EFS_DIR)/init
USB_TEST_EFS = $(EFS_DIR)/usb-test.efs
$(USB_TEST_EFS): $(OUT)/usb-test/root.proto $(EFS_DIR)/init usb-test-program
$(OUT)/usb-test/root.proto: n64/ip64/root.proto n64/tests/umass-root.patch
	mkdir -p $(@D)
	cp $< $@
	git apply --directory=$(@D) --whitespace=error n64/tests/umass-root.patch
$(EFS_DIR)/net.efs: $(OUT)/net-root/root.proto $(EFS_DIR)/init $(NET_CONFIG) $(NET_INIT) route proclaim

POWER_BIN = $(IRIX_ROOT)/sbin
ifneq ($(words $(wildcard $(addprefix $(IRIX_ROOT)/sbin/,sync sleep uadmin))),3)
POWER_BIN = $(POWER_DIR)/bin
.PHONY: efs-power-tools
efs-power-tools:
	$(MAKE) -f n64/dev/host.mk power-tools
$(EFS_DIR)/irix.efs $(EFS_DIR)/net.efs $(USB_TEST_EFS) $(MULTI_IMAGES): efs-power-tools
endif
POWER_TOOLS = $(addprefix $(POWER_BIN)/,sync sleep uadmin)
$(EFS_DIR)/irix.efs $(EFS_DIR)/net.efs $(USB_TEST_EFS): $(POWER_INIT)
$(EFS_DIR)/irix.efs $(EFS_DIR)/net.efs $(USB_TEST_EFS) $(MULTI_IMAGES): $(POWER_STAGE)

$(EFS_DIR)/probe.efs $(EFS_DIR)/irix.efs $(EFS_DIR)/net.efs $(USB_TEST_EFS) $(MULTI_IMAGES): $(MKFS_EFS) efs-force
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(EFS_DIR)/build.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	echo IP64 > "$$tmp/stamp"; echo 'is:s:initdefault:' > "$$tmp/inittab"; echo TZ=UTC0 > "$$tmp/TIMEZONE"; \
	root=.; $(if $(filter %/init,$^),root=$$(cd "$(IRIX_ROOT)" && pwd -P); cp $(EFS_DIR)/init "$$tmp/init";) \
	$(if $(filter usb-test-program,$^),cp out/ip64-user/umass-test out/ip64-user/volume-test "$$tmp/";) \
	$(if $(filter route,$^),cp $(NET_CONFIG) $(NET_TOOLS) "$$tmp/"; cp $(NET_INIT) "$$tmp/inittab";) \
	$(if $(filter terminals,$^),$(stage_commands) cp $(MULTI_CONFIG) $(MULTI_TOOLS) $(TERMINFO_FILES) $(filter %/shadow,$^) "$$tmp/"; cp $(IDO_OUT)/unix.n64 "$$tmp/unix";) \
	$(if $(filter %/init,$^),cp $(POWER_SCRIPTS) $(POWER_TOOLS) "$$tmp/"; cat $(if $(filter terminals,$^),$(MULTI_INIT),$(POWER_INIT)) >> "$$tmp/inittab";) \
	(cd "$$tmp" && SOURCE_DATE_EPOCH="$(EFS_EPOCH)" ../mkfs_efs -q -R "$$root" \
	    image $(EFS_GEOMETRY) "$(CURDIR)/$(filter %.proto,$^)"); \
	cmp -s "$$tmp/image" $@ || mv "$$tmp/image" $@; \
	shasum -a 256 $@

$(EFS_DIR)/flash.bin: $(EFS_DIR)/probe.efs
$(EFS_DIR)/user.bin: $(EFS_DIR)/irix.efs
$(EFS_DIR)/flash.bin $(EFS_DIR)/user.bin: $(OUT)/test-root
	umask 077; $(OUT)/test-root $(filter %.efs,$^) $@

# The original Indy probe was built at epoch 953258053. Its digest tests
# the full disk format independently of the host reader.
.PHONY: check-efs check-rootfs
check-efs: mkfs_efs n64/tests/efs.proto $(EFS_ORIG)/mkfs/testproto
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(EFS_DIR)/test.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	(cd "$$tmp"; \
	    export SOURCE_DATE_EPOCH=953258053; \
	    echo IP64 >stamp; \
	    ../mkfs_efs -q probe 2048 128 1 32 512 1 1 "$(abspath n64/tests/efs.proto)"; \
	    echo '7a1b4424d416068fdae41e2390cda73d6316b120abb612ff49a428380de7d57a  probe' | shasum -a 256 -c -; \
	    ../efscat probe /probe >read; cmp read stamp; \
	    test "$$(../efscat --space probe)" = 'probe: 1024 KiB, 750 KiB free, 127 free inodes'; \
	    ../mkfs_efs -q special 2048 128 1 32 512 1 1 "$(abspath $(EFS_ORIG)/mkfs/testproto)"; \
	    cat probe probe >large; echo tail >>large; \
	    echo 'none 8192 256 d--755 0 0 a d--755 0 0 b d--755 0 0 $$' >proto; \
	    echo 'data ---600 1 2 /large' >>proto; \
	    awk 'BEGIN { for(i=1;i<=80;i++) print "link"i, "l--777 0 0 ../data" }' >>proto; \
	    echo '$$ $$' >>proto; \
	    for name in one two; do ../mkfs_efs -q -R . $$name $(EFS_GEOMETRY) proto; done; \
	    cmp one two; ../efscat one /a/b/../data >read; cmp read large; \
	    ../efscat one /a/link80 >read; printf %s ../data | cmp - read; \
	    echo 'none 128 16 d--755 0 0 : truncated' >bad; \
	    if ../mkfs_efs -q partial 128 16 1 32 32 1 1 bad 2>err; then exit 1; fi; \
	    grep -q 'premature EOF' err; test ! -e partial; \
	    if ../mkfs_efs -q -R . partial 128 16 1 32 32 1 1 proto 2>err; then exit 1; fi; \
	    grep -q 'cannot allocate space' err; test ! -e partial; \
	    if ../mkfs_efs -q one $(EFS_GEOMETRY) 2>err; then exit 1; fi; cmp one two; \
	    printf X | dd of=two bs=1 seek=512 conv=notrunc 2>/dev/null; \
	    if ../efscat two /a/data >read 2>err; then exit 1; fi; grep -q 'bad EFS checksum' err; \
	); echo 'PASS mkfs_efs disk format, prototypes, round trip and failure handling'

define check_power
for p in $(POWER_SCRIPTS); do $(EFSCAT) "$$disk" "/etc/$${p##*/}" | cmp - "$$p"; done; \
for p in $(POWER_TOOLS); do $(EFSCAT) "$$disk" "/sbin/$${p##*/}" | cmp - "$$p"; done
endef

check-rootfs: check-efs ido-rootfs ido-net-rootfs
	@set -eu; umask 077; \
	tmp=$$(mktemp $(EFS_DIR)/read.XXXXXX); trap 'rm -f "$$tmp"' EXIT; \
	for image in irix net; do \
	    case $$image in irix) proto=n64/ip64/root.proto;; net) proto=$(OUT)/net-root/root.proto;; esac; \
	    files=$$($(EFS_PATHS) "$$proto"); \
	    disk=$(EFS_DIR)/$$image.efs; test "$$(wc -c < "$$disk")" -eq 4194304; \
	    for path in sbin/init $$files; do \
	        $(EFSCAT) "$$disk" "/$$path" >"$$tmp"; cmp "$$tmp" "$(IRIX_ROOT)/$$path"; \
	    done; \
	    $(EFSCAT) "$$disk" /etc/init >"$$tmp"; printf %s ../sbin/init | cmp - "$$tmp"; \
	    $(EFSCAT) "$$disk" /etc/inittab >"$$tmp"; \
	    { if test "$$image" = net; then cat $(NET_INIT); else echo 'is:s:initdefault:'; fi; cat $(POWER_INIT); } | cmp - "$$tmp"; \
	    $(check_power); \
	    $(EFSCAT) "$$disk" /etc/TIMEZONE >"$$tmp"; echo TZ=UTC0 | cmp - "$$tmp"; \
	    if test "$$image" = net; then \
	        $(EFSCAT) "$$disk" /etc/resolv.conf >"$$tmp"; printf %s ../var/resolv.conf | cmp - "$$tmp"; \
	        for file in $(NET_CONFIG); do \
	            case "$$file" in */netif.options) path=config/netif.options;; *) path=$${file##*/};; esac; \
	            $(EFSCAT) "$$disk" "/etc/$$path" >"$$tmp"; cmp "$$tmp" "$$file"; \
	        done; \
	        for file in $(NET_TOOLS); do \
	            $(EFSCAT) "$$disk" "/usr/etc/$${file##*/}" >"$$tmp"; cmp "$$tmp" "$$file"; \
	        done; \
	    fi; \
	    echo "PASS $$image.efs file contents"; \
	done

.PHONY: check-multi
check-multi: multi-rootfs $(EFSCAT)
	@set -eu; disk=$(EFS_DIR)/multi.efs; test "$$(wc -c < "$$disk")" -eq $(MULTI_BYTES); \
	$(EFSCAT) "$$disk" /unix | cmp - $(IDO_OUT)/unix.n64; \
	$(EFSCAT) "$$disk" /etc/shadow | cmp - $(EFS_DIR)/accounts/shadow; \
	test "$$($(EFSCAT) "$$disk" /etc/rc2.d/S20sysetup)" = ../init.d/sysetup; \
	test "$$($(EFSCAT) "$$disk" /etc/chkconfig)" = ../sbin/chkconfig; \
	test "$$($(EFSCAT) "$$disk" /dev/log)" = ../var/adm/conslog; \
	test "$$($(EFSCAT) "$$disk" /dev/conslog)" = log; \
	test "$$($(EFSCAT) "$$disk" /etc/mtab)" = ../var/mtab; \
	test "$$($(EFSCAT) "$$disk" /usr/share/lib/terminfo/x/xterm-256color)" = xterm; \
	for file in $(MONITOR_TERMS); do $(EFSCAT) "$$disk" "/$$file" | cmp - "$(EOE_ROOT)/$$file"; done; \
	for file in $(CMD_FILES); do \
	    case "$$file" in usr/bsd/*|usr/etc/*) path=$$file;; */lib*so) path=lib/$${file##*/};; *) path=sbin/$${file##*/};; esac; \
	    $(EFSCAT) "$$disk" "/$$path" | cmp - "$(EOE_ROOT)/$$file"; \
	done; \
	test "$$($(EFSCAT) "$$disk" /usr/bsd/uptime)" = w; \
	$(EFSCAT) "$$disk" /etc/ftpusers | grep -qx root; \
	test "$$($(EFSCAT) "$$disk" /tmp)" = var/tmp; \
	test "$$($(EFSCAT) "$$disk" /dev/ptc)" = ../var/ptc; \
	for i in 0 1 2 3; do \
	    test "$$($(EFSCAT) "$$disk" /dev/ttyq$$i)" = ../var/ttyq$$i; \
	    test "$$($(EFSCAT) "$$disk" /dev/pts/$$i)" = ../ttyq$$i; \
	done; \
	$(check_power); \
	test "$$($(EFSCAT) "$$disk" /etc/inittab)" = "$$(cat n64/efs/multi/inittab $(MULTI_INIT))"; \
	for file in $(filter-out %/inittab,$(MULTI_CONFIG) $(NET_CONFIG)); do \
	    case "$$file" in *.flag) flag=$${file##*/}; path=config/$${flag%.flag};; \
	        */netif.options) path=config/netif.options;; */login.dfl) path=default/login;; \
	        */sysetup|*/network) path=init.d/$${file##*/};; *) path=$${file##*/};; esac; \
	    $(EFSCAT) "$$disk" "/etc/$$path" | cmp - "$$file"; \
	done; \
	for file in $(MULTI_TOOLS); do \
	    case "$$file" in */login) path=lib/iaf/scheme;; */mntproc) path=etc/mntproc;; \
	        */hostname|*/logger|*/w) path=usr/bsd/$${file##*/};; */syslogd|*/ntpdate|*/inetd|*/telnetd|*/netstat) path=usr/etc/$${file##*/};; \
	        *) path=sbin/$${file##*/};; esac; \
	    $(EFSCAT) "$$disk" "/$$path" | cmp - "$$file"; \
	done; \
	echo 'PASS multi.efs kernel, accounts, consoles, commands, input, procfs, process utilities, sysetup, hostname, logging, ntpdate, Telnet, FTP and uptime'

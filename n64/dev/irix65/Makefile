# Cross-build the o32 userland using the recompiled IDO 7.1 tools.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
# Never let make's built-in .y.c rule generate files in the original tree.
.SUFFIXES:
override IDO_HEADERS := 65
include n64/ido/tools.mk

M := $(N64_INST)/bin/mips64-elf-
P := n64/dev/irix65
K := orig/irix/kern
C := orig/eoe/cmd
D := out/dev/irix65
B := $(D)/obj
T := $(D)/bin

$(D)/mkinclmsg: $(C)/messages/mkinclmsg.c
	@mkdir -p $(@D)
	$(CC) -std=gnu89 -include stdlib.h $< -o $@

MSG := $(D)/include/msgs/uxsgicore.h
$(D)/include/msgs/%.h: $(C)/messages/%/msgs.src $(D)/mkinclmsg
	@mkdir -p $(@D)
	$(D)/mkinclmsg $< $(D)/$*.str $(@:.h=) $*

ICCFLAGS := -mips2 -o32 -KPIC -O1 -nostdinc -I$(D)/include -I$(K)/bsd -I$(K) \
            -Iorig/eoe/include -I$(SYSROOT)
SIMPLE := basename cat chkconfig chmod chown cmp cut date dd df diff du echo egrep env expr \
          fgrep find grep head id logname ls mkdir mv od pfmt printf pwd rm rmdir \
          sleep sort stty sulogin swap sync tail tar tee test touch tr tty uadmin \
          uname uniq wc who whoami xargs
PROGRAMS := $(SIMPLE) cksum ftp ifconfig init make pmake ping sed sh
PROGRAMS += csh ex more tput ftpd gzip passwd nawk
.PHONY: all
all: $(addprefix $(T)/,$(PROGRAMS)) $(T)/showprods
$(T)/showprods: $(B)/showprods.o
$(B)/showprods.o: $(P)/showprods.c n64/dev/product.h | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@
include $(P)/startup.mk
include $(P)/libraries.mk
include $(P)/libc.mk
include $(P)/rld/build.mk
include $(P)/libm.mk
include $(P)/commands.mk
include $(P)/terminfo.mk
include $(P)/link.mk
include $(P)/audio.mk
include $(P)/disk/tools.mk
include $(P)/pmake.mk
include $(P)/full.mk

# These programs also serve smaller images that have a different libc.
# Keep both the object tree and the header selection local to this image.
.PHONY: ip64-tools
all: ip64-tools
ip64-tools: $(LIBS) $(LC) $(START)/crt1.o $(START)/crtn.o $(MSG) \
            $(B)/libiaf/src/ia.o $(B)/libcmd/src/deflt.o
	$(MAKE) -f n64/user/Makefile USER65=$(D) multiuser

$(foreach p,$(SIMPLE),$(eval $(T)/$(p): $(B)/$(p)/$(p).o))
$(T)/cksum: $(addprefix $(B)/cksum/,cksum.o crc.o print.o sum1.o sum2.o)
$(T)/diff: $(addprefix $(B)/diff/,analyze.o io.o context.o ed.o normal.o util.o dir.o regex.o ifdef.o version.o)
$(T)/ftp: $(patsubst $(C)/bsd/ftp/%.c,$(B)/bsd/ftp/%.o,$(wildcard $(C)/bsd/ftp/*.c))
$(T)/ifconfig: $(B)/bsd/ifconfig.o
$(T)/init: $(B)/init/init.o $(B)/init/initavailmon.o
$(T)/make: $(addprefix $(B)/make/,parallel.o main.o doname.o misc.o files.o dosys.o dyndep.o mipsrules.o gram.o)
$(T)/ping: $(B)/bsd/ping.o
$(T)/sed: $(B)/sed/sed0.o $(B)/sed/sed1.o
$(T)/sh: $(patsubst $(C)/sh/%.c,$(B)/sh/%.o,$(filter-out $(C)/sh/profile.c $(C)/sh/libc.c,$(wildcard $(C)/sh/*.c)))
$(T)/tr: $(B)/tr/mtr.o $(B)/tr/str.o
$(B)/bsd/%.o: EXTRA := -D_BSD_TIME -signed -common
$(B)/diff/%.o: EXTRA := -Dsparc
$(B)/make/%.o: EXTRA := -DMKDEBUG -DOLDVPATH -I$(C)/make
$(B)/sh/%.o: EXTRA := -DACCT

PATCHED_C := $(B)/mv/mv.c $(B)/swap/swap.c $(B)/libdisk/src/mountinfo.c
PATCHED_C += $(B)/man/man.c $(B)/man/manwhat.c
$(B)/man/man.c: $(C)/man/man.c $(P)/man.patch
$(B)/man/manwhat.c: $(C)/man/manwhat.c $(P)/manwhat.patch
$(B)/mv/mv.c: $(C)/mv/mv.c $(P)/mv.patch
# The original n32 swap command passes a 64-bit off_t to printf("%lld").
$(B)/swap/swap.c: $(C)/swap/swap.c $(P)/swap.patch
$(B)/libdisk/src/mountinfo.c: $(L)/libdisk/src/mountinfo.c $(P)/mountinfo.patch
$(PATCHED_C):
	@mkdir -p $(@D)
	install -m 644 $< $@
	git apply --directory=$(@D) --whitespace=error $(filter %.patch,$^)
$(PATCHED_C:.c=.o): $(B)/%.o: $(B)/%.c $(P)/Makefile $(MSG) | setup
	$(ICC) $(ICCFLAGS) $(EXTRA) -c $< -o $@
$(B)/libdisk/src/mountinfo.o: $(P)/libraries.mk $(D)/include/libc_synonyms.h
$(B)/libdisk/src/mountinfo.o: EXTRA := -I$(INC)

# byacc's skeleton includes stdlib.h after the grammar actions. Make its
# declarations visible before expr uses malloc, free and exit.
$(B)/%.c: $(C)/%.y
	@mkdir -p $(@D)
	byacc -o $@.tab.c $<
	@{ if test "$*" = expr/expr; then echo '#include <stdlib.h>'; fi; cat $@.tab.c; } >$@

$(B)/%.o: $(C)/%.c $(P)/Makefile $(P)/commands.mk $(MSG) | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) $(EXTRA) -c $< -o $@
$(B)/%.o: $(B)/%.c $(P)/Makefile $(P)/commands.mk $(MSG) | setup
	$(ICC) $(ICCFLAGS) $(EXTRA) -c $< -o $@

# libdisk also has lazily bound SCSI routines. IP64 uses the mount table
# interface only. Keep the linker checks for references in our objects.
$(T)/df $(T)/swap: $(LIB)/libdisk.so
$(T)/df $(T)/swap: LDFLAGS65 := --allow-shlib-undefined
$(T)/%: $(P)/start.ld $(P)/link.mk $(LIB)/libgen.so $(LIB)/libw.so $(START)/crt1.o $(START)/crtn.o
	@mkdir -p $(@D)
	$(call link_o32,$@.elf)
	$(M)strip -o $@ $@.elf

# Read the finished EFS, including the product and test variants. The
# multi-call mv binary is installed as ln with cp and mv symlinks.
IDO_MEDIA := $(abspath out/dev/media/ido71)
OS_MEDIA := $(abspath out/dev/media/os)
IDO_TOOLS := driver uld as0 as1 coff/ar coff/nm coff/size coff/strip ugen ujoin umerge uopt usplit
IDO_CC := acpp cfe copt
IDO_ELF := lib/cpp usr/sbin/mipscheck $(addprefix usr/lib/,libexc.so $(IDO_CC) $(IDO_TOOLS))
OS_ELF := usr/sbin/makerom usr/sbin/r4300_check $(addprefix usr/lib/PR/,nld rspboot.o gspF3DEX2.fifo.o gspF3DEX2.xbus.o)
IP64_COMMANDS := lib/iaf/scheme $(addprefix usr/bsd/,w logger hostname) \
    $(addprefix usr/etc/,inetd telnetd ntpdate netstat syslogd route proclaim) \
    $(addprefix sbin/,getty su suattr n64input mknod mount ps hinv lsusb top killall)
SYSTEM_ELF := $(PROGRAMS) $(IP64_COMMANDS) $(LIBS) $(LC) $(LM) rld unix
SYSTEM_ELF += $(AL) $(if $(AUDIO_TEST),$(AL_BIN))
SDK_ELF := $(IDO_ELF) $(OS_ELF) showprods crt1.o crtn.o

# The prototype supplies names only. Read the public headers, startup
# objects and libraries from EFS, with no fallback to the host sysroot.
.PHONY: check-headers
check-headers:
	@set -eu; umask 077; \
	tmp=$$(mktemp -d $(D)/headers.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	mkdir -p "$$tmp/usr/include/procfs" "$$tmp/usr/lib" "$$tmp/lib"; \
	count=0; \
	while read -r name mode uid gid path; do \
	    case "$$path" in \
	        /usr/include/../*|/usr/include/*/../*) exit 1;; \
	        /usr/include/*) \
	            dir="$$tmp$${path%/*}"; test -d "$$dir" || mkdir -p "$$dir"; \
	            "$(EFSCAT)" "$(EFS)" "$$path" > "$$tmp$$path"; \
	            case "$$path" in *.h) count=$$((count + 1));; esac;; \
	    esac; \
	done < "$(PROTO)"; \
	test "$$("$(EFSCAT)" "$(EFS)" /usr/include/procfs/procfs.h)" = ../sys/procfs.h; \
	ln -s ../sys/procfs.h "$$tmp/usr/include/procfs/procfs.h"; \
	for path in /usr/lib/crt1.o /usr/lib/crtn.o /lib/libc.so.1 /lib/libcurses.so; do \
	    "$(EFSCAT)" "$(EFS)" "$$path" > "$$tmp$$path"; \
	done; \
	$(MAKE) -f n64/user/Makefile netstat USER65="$$tmp" START="$$tmp/usr/lib" \
	    NS_CC='$$(ICC) -D_BSD_TIME -signed -nostdinc -I$$(USER65)/usr/include $$(ABI)'; \
	"$(EFSCAT)" "$(EFS)" /usr/etc/netstat | cmp - "$$tmp/ip64-user/netstat"; \
	echo "PASS $$count installed headers, rebuilt netstat matches EFS"

.PHONY: verify
verify:
	@set -eu; test -s "$(EFS)"; test -s "$(KERNEL)"; \
	"$(EFSCAT)" --check-o32 "$(EFS)" $(if $(filter 1,$(FULL_USB)),,$(words $(SYSTEM_ELF) $(if $(filter 1,$(SYSTEM_ONLY)),,$(SDK_ELF)))); \
	check_file() { \
	    "$(EFSCAT)" "$(EFS)" "$$1" | cmp - "$$2" || { echo "EFS mismatch at $$1" >&2; exit 1; }; \
	}; \
	check_link() { \
	    test "$$("$(EFSCAT)" "$(EFS)" "$$1")" = "$$2" || { echo "Bad link at $$1" >&2; exit 1; }; \
	}; \
	check_file /unix "$(KERNEL)"; \
	check_link /etc/chkconfig ../sbin/chkconfig; \
	check_link /usr/sbin/smake pmake; \
	check_file /usr/include/make/releasedefs $(D)/rules/releasedefs; \
	for f in $(PMAKE)/lib/mk/*.mk; do check_file /usr/include/make/$${f##*/} "$$f"; done; \
	if test "$(FULL_USB)" = 1; then \
	    for p in $(filter-out inst,$(FULL_TOOLS)); do check_file /usr/bin/$$p $(T)/$$p; done; \
	    check_file /usr/sbin/inst $(T)/inst; \
	    kit=/usr/local/n64kit/niff; \
	    check_file $$kit/nifftools/nt2nb $(T)/niff; \
	    check_link $$kit/nifftools/checknb2 nt2nb; \
	    check_link $$kit/nvfview/nvf2bin ../nifftools/nt2nb; \
	fi; \
	check_file /usr/lib/libaudio.so.1 "$(AL)"; \
	check_link /usr/lib/libaudio.so libaudio.so.1; check_link /dev/hdsp ../hw/hdsp; \
	$(if $(AUDIO_TEST),for p in $(AL_BIN); do check_file /sbin/$${p##*/} $$p; done;) \
	for p in mkfs fsck; do check_file "/sbin/$$p" "$(P)/disk/$$p"; done; \
	for p in $(PROGRAMS); do \
	    case $$p in \
	        ftp|head) path=/usr/bsd/$$p;; \
	        ftpd|ifconfig|ping) path=/usr/etc/$$p;; \
	        pmake) path=/usr/sbin/$$p;; \
	        mv) path=/sbin/ln;; \
	        *) path=/sbin/$$p;; \
	    esac; \
	    check_file "$$path" "$(T)/$$p"; \
	done; \
	for path in $(IP64_COMMANDS); do \
	    p=$${path##*/}; if test "$$p" = scheme; then p=login; fi; \
	    file="$(D)/ip64-user/$$p"; \
	    check_file "/$$path" "$$file"; \
	    $(M)readelf -lW "$$file" | grep -Fq 'Requesting program interpreter: /lib/libc.so.1]' || \
	        { echo "Expected shared o32 libc for /$$path" >&2; exit 1; }; \
	done; \
	for lib in $(notdir $(LIBS) $(LC)); do check_file "/lib/$$lib" "$(LIB)/$$lib"; done; \
	check_file /usr/lib/libm.so "$(LM)"; \
	check_file /lib/rld "$(RLD)/rld"; \
	for t in $(TERMS); do check_file "/usr/share/lib/terminfo/$$t" "$(D)/terminfo/$${t#*/}"; done; \
	rld=$$($(M)readelf -lW "$(RLD)/rld" | while read -r type off va rest; do \
	    if test "$$type" = LOAD; then echo "$$va"; break; fi; done); test -n "$$rld"; \
	$(M)readelf -lW $(LC) | while read -r type off va pa filesz memsz rest; do \
	    if test "$$type" = LOAD && test $$((va + memsz)) -gt $$((rld)); then \
	        echo 'The o32 libc must end below the fixed /lib/rld mapping' >&2; exit 1; \
	    fi; \
	done; \
	echo 'Verified $(words $(PROGRAMS) $(IP64_COMMANDS)) commands, $(words $(LIBS) $(LC) $(LM) $(AL)) source libraries, IP64 rld, terminfo and /unix'; \
	if test "$(SYSTEM_ONLY)" = 1; then \
	    echo 'Verified standalone system without IDO or SDK'; exit 0; \
	fi; \
	for h in math.h svr4_math.h internal/math_core.h; do check_file "/usr/include/$$h" "$(SYSROOT)/$$h"; done; \
	for f in checkmath checkmath.c checkcis.s; do check_file "/sdk/$$f" "$(P)/$$f"; done; \
	tmp=$$(mktemp -d $(D)/verify.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	(cd "$$tmp"; mkdir -p lib usr/sbin usr/lib/coff usr/lib/PR; \
	    $(abspath out/dev/inst) $(IDO_MEDIA)/compiler_eoe.idb $(IDO_MEDIA)/compiler_eoe.sw lib/cpp usr/sbin/mipscheck; \
	    $(abspath out/dev/inst) $(IDO_MEDIA)/c_dev.idb $(IDO_MEDIA)/c_dev.sw $(addprefix usr/lib/,$(IDO_CC)); \
	    $(abspath out/dev/inst) $(IDO_MEDIA)/c_eoe.idb $(IDO_MEDIA)/c_eoe.sw usr/lib/libexc.so; \
	    $(abspath out/dev/inst) $(IDO_MEDIA)/compiler_dev.idb $(IDO_MEDIA)/compiler_dev.sw $(addprefix usr/lib/,$(IDO_TOOLS)); \
	    mkdir -p usr/include/make; \
	    $(abspath out/dev/inst) $(OS_MEDIA)/ultra.idb $(OS_MEDIA)/ultra.dev $(OS_ELF) usr/lib/libultra_rom.a usr/include/make/PRdefs); \
	check_file /usr/include/make/PRdefs "$$tmp/usr/include/make/PRdefs"; \
	for h in audio.h dmedia/audio.h sys/hdsp.h sys/ip64hid.h; do check_file /usr/include/$$h n64/ip64/include/$$h; done; \
	check_file /usr/sbin/showprods "$(T)/showprods"; \
	check_file /sdk/altone.c "$(P)/altone.c"; \
	for f in $(IDO_ELF) $(OS_ELF) usr/lib/libultra_rom.a; do check_file "/$$f" "$$tmp/$$f"; done; \
	for t in cc as ld ar nm size strip; do check_link "/usr/bin/$$t" "../lib/$$t"; done; \
	for t in cc as; do check_link "/usr/lib/$$t" driver; done; \
	check_link /usr/lib/old_ld uld; \
	if test "$(FULL_USB)" = 1; then \
	    check_file /usr/lib/ld "$(T)/cxxld"; check_link /usr/bin/CC ../lib/driver; \
	    for t in $(filter-out inst,$(FULL_TOOLS)); do check_file "/usr/bin/$$t" "$(T)/$$t"; done; \
	    check_file /usr/lib/libimage.a "$(LIB)/libimage.a"; check_file /usr/include/gl/image.h "$(P)/image.h"; \
	    check_file /usr/sbin/makemask "$(P)/makemask"; check_file /sdk/check-demos "$(P)/check-demos"; \
	    check_file /usr/sbin/flt2c out/dev/usb-extra/flt2c; \
	else check_link /usr/lib/ld uld; fi; \
	for t in ar nm size strip; do check_link "/usr/lib/$$t" "coff/$$t"; done; \
	LC_ALL=C $(M)readelf -Wh "$$tmp/usr/lib/libultra_rom.a" >"$$tmp/headers"; \
	awk '/Class:/ {n++; if ($$2 != "ELF32") bad=1} /Flags:.*abi2/ {bad=1} \
	    END {if (!n || bad) exit 1; print "Verified", n, "o32 libultra objects"}' "$$tmp/headers"; \
	for obj in crt1.o crtn.o; do check_file "/usr/lib/$$obj" "$(START)/$$obj"; done; \
	echo 'Verified IP64 showprods, rebuilt startup files and o32 tools from IDO 7.1'

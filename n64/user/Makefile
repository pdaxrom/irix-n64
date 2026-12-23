# Build IRIX network and console utilities for the o32 images.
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

.PHONY: all runtime route proclaim terminals
REBSD ?= $(HOME)/Work/N64/retrobsd
TERMINALS := $(D)/getty $(D)/login $(D)/suattr $(D)/n64input
terminals: $(TERMINALS)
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
$(addprefix $(D)/,getty.o login.o suattr.o ia.o deflt.o cap_env.o n64input.o): $(D)/compat/ctype.h $(RULES) $(ICC)
	$(ICC) -I$(D)/compat $(CF) $(EXTRA) -c $(filter %.c,$^) -o $@

$(D)/getty.elf: $(D)/getty.o $(D)/cap_acquire.o $(D)/cap_posix.o
$(D)/suattr.elf: $(addprefix $(D)/,suattr.o cap_env.o cap_acquire.o cap_posix.o)
$(D)/login.elf: $(addprefix $(D)/,login.o ia.o deflt.o cap_env.o cap_acquire.o cap_posix.o)
$(D)/login.elf: EXTRA_LIB := $(LIB)/libgen.a
$(D)/n64input.elf: $(D)/n64input.o
$(D)/route.elf: $(OBJS)
$(D)/proclaim.elf: $(CLIENT)
$(D)/route.elf $(D)/proclaim.elf $(addsuffix .elf,$(TERMINALS)): $(D)/.runtime
	$(M)ld -EB -m elf32ebmip -static -e __start -o $@ $(LIB)/crt1.o $(filter %.o,$^) $(EXTRA_LIB) $(LIB)/libc.a $(LIB)/crtn.o

$(D)/route $(D)/proclaim $(TERMINALS): %: %.elf
	$(M)strip -o $@ $<
	$(M)readelf -hl $@ > $@.headers
	grep -q 'Class:.*ELF32' $@.headers
	grep -q 'Data:.*big endian' $@.headers
	grep -q 'Flags:.*mips2' $@.headers
	! grep -E 'INTERP|DYNAMIC' $@.headers

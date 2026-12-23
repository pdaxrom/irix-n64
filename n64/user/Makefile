# Build IRIX network utilities for the o32 single-user image.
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

.PHONY: all runtime route proclaim
all: route proclaim
route: $(D)/route
proclaim: $(D)/proclaim
runtime: $(D)/.runtime

$(D):
	mkdir -p $@

# crt1.o is a hard link to acrt1.o in the archive.
$(D)/.runtime: $(SDK)/$(IDO_HEADERS)/.headers $(RULES) | $(D)
	tar -xf $(SDK)/$(ARCHIVE) -C $(D) $(addprefix usr/lib/nonshared/,acrt1.o crt1.o crtn.o libc.a)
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

$(D)/route.elf: $(OBJS)
$(D)/proclaim.elf: $(CLIENT)
$(D)/route.elf $(D)/proclaim.elf: $(D)/.runtime
	$(M)ld -EB -m elf32ebmip -static -e __start -o $@ $(LIB)/crt1.o $(filter %.o,$^) $(LIB)/libc.a $(LIB)/crtn.o

$(D)/route $(D)/proclaim: %: %.elf
	$(M)strip -o $@ $<
	$(M)readelf -hl $@ > $@.headers
	grep -q 'Class:.*ELF32' $@.headers
	grep -q 'Data:.*big endian' $@.headers
	grep -q 'Flags:.*mips2' $@.headers
	! grep -E 'INTERP|DYNAMIC' $@.headers

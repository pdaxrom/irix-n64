# IRIX shared objects for the o32 commands and native cc.
L := orig/eoe/lib
LIB := $(D)/lib
LIBS := $(addprefix $(LIB)/,libgen.so libw.so libmalloc.so libcrypt.so libdisk.so libcurses.so)
all: $(LIBS)

libobjects = $(patsubst $(L)/%.c,$(B)/%.o,$(wildcard $(L)/$(1)/src/$(2)*.c))
$(LIB)/libgen.so: $(call libobjects,libgen)
$(LIB)/libmalloc.so: $(call libobjects,libmalloc)
$(LIB)/libdisk.so: $(call libobjects,libdisk)
$(LIB)/libcrypt.so: $(filter-out %/cryptbuf.o,$(call libobjects,libcrypt))
$(B)/libcrypt/src/des_crypt.o: EXTRA := -DINTERNATIONAL
$(LIB)/libw.so: $(call libobjects,libw,wmisc/) $(call libobjects,libw,wstring/)
$(B)/libw/%.o: EXTRA := -D_SGI_MP_SOURCE -I$(L)/libw/inc
$(B)/libmalloc/%.o: EXTRA := -DLIBMALLOC -D_SGI_MP_SOURCE -I$(L)/libmalloc
$(B)/libgen/%.o: EXTRA := -DNDEBUG -U__INLINE_INTRINSICS -I$(L)/libgen/src

# Use printf for portable escapes and set the bool/num boundary after
# substitutions, since GNU ed drops marks on replaced lines.
SCR := $(L)/libcurses/screen/src
GEN := $(B)/screen
GENERATORS := $(addprefix $(SCR)/,caps copyright.h keyname.sh) $(wildcard $(SCR)/*.ed)
GENERATED := keyname.c termcap.c tiget.c tnames.c tinames.c tifnames.c tifget.c
SCREEN_TOOLS := captoinfo.c cexpand.c chgtinfo.c doprnt.c doscan.c getopt.c \
                iexpand.c infocmp.c infotocap.c otermcap.c print.c show.c \
                testterminfo.c tic_%.c tput.c vsprintf.c
SCREEN_SRC := $(filter-out $(SCREEN_TOOLS),$(notdir $(wildcard $(SCR)/*.c)))
$(GEN)/.generated: $(GENERATORS) $(P)/maketerm.patch $(P)/libraries.mk
	@mkdir -p $(@D)
	install -m 644 $(GENERATORS) $(@D)
	git apply --directory=$(@D) --whitespace=error $(P)/maketerm.patch
	cd $(@D) && set -e && grep 'KEY_' caps > keycaps && : > tiget.c && \
	    for f in maketerm curses termcap tifget tiget; do ed -s < $$f.ed; done && \
	    sh keyname.sh && grep -q '^#define lab_f9 .*_s101$$' term.h && touch .generated
$(addprefix $(GEN)/,$(GENERATED)): $(GEN)/.generated
$(LIB)/libcurses.so: $(addprefix $(GEN)/,$(SCREEN_SRC:.c=.o) $(GENERATED:.c=.o))
$(GEN)/%.o: EXTRA := -DNOBLIT -I$(GEN) -I$(SCR)
$(GEN)/%.o: $(SCR)/%.c $(GEN)/.generated $(P)/libraries.mk | setup
	$(ICC) $(ICCFLAGS) $(EXTRA) -c $< -o $@
$(GEN)/%.o: $(GEN)/%.c $(GEN)/.generated $(P)/libraries.mk | setup
	$(ICC) $(ICCFLAGS) $(EXTRA) -c $< -o $@
INC := orig/irix/lib/libc/inc
$(D)/include/libc_synonyms.h: $(INC)/synonyms.h
	@mkdir -p $(@D)
	cp -f $< $@
$(D)/include/sys/fs/xfs_%.h: $(K)/fs/xfs/xfs_%.h
	@mkdir -p $(@D)
	cp -f $< $@
$(B)/libdisk/src/diskinfo.o $(B)/libdisk/src/superblk.o: \
    $(addprefix $(D)/include/sys/fs/xfs_,types.h inum.h log.h trans.h sb.h)
$(B)/%.o: $(L)/%.c $(P)/libraries.mk $(D)/include/libc_synonyms.h $(MSG) | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) $(EXTRA) -I$(INC) -c $< -o $@

# Use fixed preferred addresses and a read-only registry for parallel
# builds. Give the larger IDO curses text room below the libc mapping.
$(LIB)/libdisk.so: BASE := -T 0c300000 -D 0c31d000
$(LIB)/libw.so: BASE := -T 0f8c0000 -D 0f8d4000
$(LIB)/libmalloc.so: BASE := -T 0f900000 -D 0f914000
$(LIB)/libgen.so: BASE := -T 0f920000 -D 0f93c000
$(LIB)/libcrypt.so: BASE := -T 0f960000 -D 0f974000
$(LIB)/libcurses.so: BASE := -T 0d000000 -D 0d080000
$(LIB)/so_locations:
	@mkdir -p $(@D)
	@: > $@
$(LIB)/libcurses.so: $(L)/libcurses/screen/common.exports
$(filter-out $(LIB)/libcurses.so,$(LIBS)): $(LIB)/%.so: $(L)/%/common.exports
$(LIB)/%.so: $(LIB)/libc.so.1 $(OLDLD) $(LIB)/so_locations
	$(OLDLD) -mips2 -shared -check_registry $(LIB)/so_locations $(BASE) \
	    -soname $(@F) -exports_file $(filter %/common.exports,$^) \
	    -o $@ $(filter %.o,$^) $(LC)

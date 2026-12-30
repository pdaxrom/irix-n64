# IRIX libc is also the ELF interpreter. Its __exec_rld entry maps /lib/rld.
include $(P)/libc-files.mk
CL := orig/irix/lib/libc
CS := $(CL)/src
LIBC_SRC += net/gethostnam.c
R := $(B)/libc
LC := $(LIB)/libc.so.1
LC_OBJ := $(sort $(addprefix $(R)/,$(addsuffix .o,$(basename $(LIBC_SRC)))))
LC_FLAGS := -DNDEBUG -U__MATH_HAS_NO_SIDE_EFFECTS -D_SGI_COMPILING_LIBC \
            -U__INLINE_INTRINSICS -D_SGI_MP_SOURCE -I$(CL)/inc
$(R)/net/%.o: LC_EXTRA := -DBSD=43 -DALLOW_RES_DEBUG -DRESOLVSORT
$(R)/yp/%.o: LC_EXTRA := -Iorig/eoe/include/rpcsvc -I$(SYSROOT)/rpcsvc
$(R)/term/%.o: LC_EXTRA := -D_OLD_TERMIOS
$(R)/rld/%.o: LC_EXTRA := -DLIBC_ELFMAP
$(R)/mdbm/%.o: LC_EXTRA := -DMDBM_LIBC
$(R)/aio/%.o: LC_EXTRA := -D__AIO_52_COMPAT__
$(R)/strings/bcmp.o: LC_EXTRA := -DISBCMP

$(D)/include/cmplrs/host.h: $(P)/host.h
	@mkdir -p $(@D)
	cp -f $< $@
$(D)/include/sys/t6api_private.h: $(K)/bsd/sesmgr/t6api_private.h
	@mkdir -p $(@D)
	cp -f $< $@
$(R)/gen/regerror.o: $(D)/include/msgs/uxlibc.h
$(R)/locale/nl_usage.o $(R)/locale/sgi_dofmt.o: $(MSG)
$(R)/rld/elfmap.o $(R)/rld/get_rld.o: $(D)/include/cmplrs/host.h
$(R)/sesmgr/sesmgr_t6api.o: $(D)/include/sys/t6api_private.h

# The embedded system has no nsd. Use IRIX's BIND host lookup backend.
$(R)/net/gethostnam.c: $(CS)/net/gethostnam.c $(P)/libc-bind.patch
$(R)/ns/ns_hosts.c: $(CS)/ns/ns_hosts.c $(P)/libc-hosts.patch
$(R)/net/gethostnam.c $(R)/ns/ns_hosts.c:
	@mkdir -p $(@D)
	install -m 644 $< $@
	git apply --directory=$(R) --whitespace=error $(filter %.patch,$^)
$(R)/net/gethostnam.o: LC_EXTRA := -DBSD=43 -DIP64 -I$(CS)/net
$(R)/ns/ns_hosts.o: LC_EXTRA := -I$(CS)/ns
$(R)/net/gethostnam.o $(R)/ns/ns_hosts.o: $(R)/%.o: $(R)/%.c
	$(libc_compile)

# The public RPC headers do not declare the private table in rpc/svc.c.
$(R)/rpc/svc_run.c: $(CS)/rpc/svc_run.c $(P)/libc-rpc.patch
	@mkdir -p $(@D)
	install -m 644 $< $@
	git apply --directory=$(@D) --whitespace=error $(P)/libc-rpc.patch

HOST_C89 := $(CC) -std=gnu89 -include string.h -include stdlib.h
$(R)/gen/.errlist: $(CS)/gen/mkerrlist.c $(CS)/gen/errlist
	@mkdir -p $(@D)
	$(HOST_C89) $< -o $(@D)/mkerrlist
	cd $(@D) && ./mkerrlist $(abspath $(CS))/gen/errlist && touch .errlist
$(R)/gen/errlst.c $(R)/gen/new_list.c: $(R)/gen/.errlist

# Generate the IRIX iconv conversion matrix and symbol table with the
# original host tools. mbwcoffs emits offsets in pointer-sized units.
COMPUTED := $(R)/computed_include
ICONV := $(R)/iconv
M4 := $(wildcard $(CS)/iconv/*.m4)
$(COMPUTED)/.tools: $(addprefix $(CS)/computed_include/,matrix.c make_table.c mbwcoffs.c) \
                    orig/eoe/include/iconv_cnv.h $(P)/libc.mk | setup
	@mkdir -p $(@D)
	cp -f orig/eoe/include/iconv_cnv.h $(SYSROOT)/sgidefs.h $(@D)
	@echo '#include <stdlib.h>' > $(@D)/malloc.h
	$(HOST_C89) $(CS)/computed_include/matrix.c -o $(@D)/matrix
	$(HOST_C89) -I$(@D) '-Doserror()=errno' $(CS)/computed_include/make_table.c -o $(@D)/make_table
	$(HOST_C89) -I$(@D) -include stdio.h $(CS)/computed_include/mbwcoffs.c -o $(@D)/mbwcoffs
	cd $(@D) && ./matrix > iconv_top_include.m4 && ./mbwcoffs > mbwc_wrap.h && touch .tools
$(ICONV)/.generated: $(COMPUTED)/.tools $(M4) $(addprefix $(CS)/iconv/,nonshrsyms.syms nonshrtab.c mbwc_wrap.s)
	@mkdir -p $(@D)
	cp -f $(filter-out $<,$^) $(@D)
	cd $(@D) && $(GM4) -B65536 -D__date__=IRIX iconv_top_src.m4 > iconv.c && \
	    $(GM4) -B65536 -D__date__=IRIX stdlib_top_src.m4 > stdlib.c && \
	    cat nonshrsyms.syms stdlib.syms iconv.syms > symtab.syms && \
	    ../computed_include/make_table symtab.syms symtab.h && touch .generated
$(addprefix $(ICONV)/,iconv.c stdlib.c nonshrtab.c mbwc_wrap.s): $(ICONV)/.generated

$(LC_OBJ): $(P)/libc.mk $(P)/libc-files.mk | setup
define libc_compile
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) $(LC_FLAGS) $(LC_EXTRA) -c $< -o $@
endef
$(R)/%.o: $(CS)/%.c
	$(libc_compile)
$(R)/%.o: $(CS)/%.s
	$(libc_compile)
# The syscall macros use traditional /**/ token concatenation.
$(addprefix $(R)/,proc/%.o signal/%.o sys/%.o timers/%.o sesmgr/%.o): LC_EXTRA = $(if $(filter %.s,$<),-cckr)
$(R)/strings/memcmp.o: $(CS)/strings/bcmp.s
	$(libc_compile)
$(R)/rpc/svc_run.o: $(R)/rpc/svc_run.c
	$(libc_compile)
$(R)/gen/%.o: $(R)/gen/%.c $(R)/gen/.errlist
	$(libc_compile)
$(addprefix $(ICONV)/,iconv.o stdlib.o nonshrtab.o): $(ICONV)/%.o: $(ICONV)/%.c $(ICONV)/.generated
	$(libc_compile)
$(ICONV)/mbwc_wrap.o: $(ICONV)/mbwc_wrap.s $(ICONV)/.generated
	$(libc_compile)

# as0 cannot handle the long run of blank lines from synonyms.h.
# Keep the preprocessor line markers for source locations.
MATH_ASM := finite fpgetmask fpgetrnd fpgetsticky fpsetmask fpsetrnd fpsetsticky isnand isnanf logb modf
$(addprefix $(R)/math/,$(addsuffix .o,$(MATH_ASM))): $(R)/math/%.o: $(CS)/math/%.s
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) $(LC_FLAGS) -cckr -E $< > $@.i
	grep -v '^[[:space:]]*$$' $@.i > $@.s
	$(ICC) $(ICCFLAGS) -c $@.s -o $@

# Match the IRIX libc link rule. Putting .rodata in the writable segment
# would charge 72 KiB of logical swap per process on this build.
# Keep the stock data address. Allow extra text space below it because
# /lib/rld is an ET_EXEC with a fixed mapping starting at 0x0fb60000.
$(LC): $(LC_OBJ) $(CL)/common.exports $(OLDLD) $(LIB)/so_locations
	$(OLDLD) -mips2 -shared -rdata_shared -check_registry $(LIB)/so_locations \
	    -T 0f9c0000 -D 0fb4c000 -soname libc.so.1 -e __exec_rld \
	    -exports_file $(CL)/common.exports -o $@ $(LC_OBJ)

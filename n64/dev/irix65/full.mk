include $(P)/full-tools.mk
.PHONY: full-tools
full-tools: $(addprefix $(T)/,$(FULL_TOOLS)) $(T)/manwhat $(T)/getcatNAME $(T)/niff
$(T)/getcatNAME: $(B)/man/getcatNAME.o
$(T)/manwhat: $(addprefix $(B)/man/,manwhat.o gzip.o inflate.o unlzw.o)
$(foreach p,$(FULL_SIMPLE),$(eval $(T)/$(p): $(B)/$(p)/$(p).o))
$(T)/ul: $(LIB)/libcurses.so
$(T)/man: $(addprefix $(B)/man/,man.o path.o glob2regex.o) $(LIB)/libcurses.so
$(B)/man/%.o: EXTRA := -I$(C)/man -I$(GEN) -common
$(B)/ul/ul.o: EXTRA := -I$(GEN)
$(T)/inst: $(B)/inst.o
$(T)/niff: $(B)/niff.o
$(B)/inst.o: n64/dev/product.h
full-tools: $(T)/cxxld $(LIB)/libimage.a
$(T)/cxxld: $(B)/cxxld.o
$(T)/file: $(B)/file/file.o $(B)/libcmd/src/magic.o $(B)/fileelf.o
$(T)/imgsize: $(B)/imgtools.o $(B)/image.o
$(B)/imgtools.o $(B)/image.o: $(P)/image.h
$(LIB)/libimage.a: $(B)/image.o
	@mkdir -p $(@D)
	$(M)ar rcs $@ $<
$(addprefix $(B)/,inst.o niff.o cxxld.o fileelf.o image.o imgtools.o): $(B)/%.o: $(P)/%.c | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@
include $(P)/text.mk

# Build the interpreter from IRIX's Perl sources. The SDK scripts need
# the core language and binary stdio, without any loadable extensions.
PERL65 := $(C)/perl5/perl5.004_04
PERL_CORE := miniperlmain perl gv toke perly op regcomp dump util mg hv av run \
             pp_hot sv pp scope pp_ctl pp_sys doop doio regexec taint deb universal globals perlio
$(T)/perl: $(addprefix $(B)/perl/,$(addsuffix .o,$(PERL_CORE))) $(LM) $(LIB)/libcrypt.so
$(B)/perl/config.h: $(PERL65)/config.sh $(PERL65)/config_h.SH $(P)/full.mk
	@mkdir -p $(@D)
	install -m 644 $(PERL65)/config_h.SH $(@D)/
	printf '%s\n' '. $(abspath $<)' 'archname=irix-o32' \
	    'archlib=/usr/share/lib/perl5/$$archname/5.00404; archlibexp=$$archlib' \
	    'sitearch=/usr/share/lib/perl5/site_perl/$$archname; sitearchexp=$$sitearch' \
	    'd_mymalloc=undef; usemymalloc=n' >$(@D)/config.sh
	cd $(@D) && sh config_h.SH
$(B)/perl/%.o: $(PERL65)/%.c $(B)/perl/config.h | setup
	$(ICC) $(ICCFLAGS) -I$(B)/perl -I$(PERL65) -D_BSD_SIGNALS -D_BSD_TYPES \
	    -D_BSD_TIME -DLANGUAGE_C -common -c $< -o $@

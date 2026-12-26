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
$(B)/inst.o $(B)/niff.o: $(B)/%.o: $(P)/%.c | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@
include $(P)/text.mk

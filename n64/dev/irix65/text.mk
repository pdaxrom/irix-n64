# Only the five missing text filters and their data come from BSD.
BSD_CMD ?= /Volumes/Distr/IRIX/src/RISC_os-src/bsd_cmd
TX := $(D)/bsd-text
RF := n1 n2 n3 n4 n5 n7 n8 n9 ni nii hytab suftab
EQ := e diacrit eqnbox font fromto funny glob integral io lex lookup mark matrix \
      move over paren pile shift size sqrt text
TB := t. t0 t1 t2 t3 t4 t5 t6 t7 t8 t9 tb tc te tf tg ti tm ts tt tu tv
TXTFLAGS := -common -signed -w -D_BSD_TIME

$(TX)/.source: $(P)/text.mk $(P)/text.patch $(P)/roff/sgtty.h $(BSD_CMD)/Makefile
	@mkdir -p $(@D)
	@set -e; for dir in nroff troff tbl eqn neqn roff-lib; do \
	    cp -R "$(BSD_CMD)/$$dir" $(@D)/; \
	done
	git apply --directory=$(@D) --whitespace=error $(P)/text.patch
	touch $@

$(T)/nroff: $(addprefix $(B)/bsd-text/nroff/,$(addsuffix .o,$(RF) n6 n10 ntab))
$(T)/troff: $(addprefix $(B)/bsd-text/troff/,$(addsuffix .o,$(RF) t6 t10 tab3))
$(T)/tbl: $(addprefix $(B)/bsd-text/tbl/,$(addsuffix .o,$(TB)))
$(T)/eqn: $(addprefix $(B)/bsd-text/eqn/,$(addsuffix .o,$(EQ)))
$(T)/neqn: $(addprefix $(B)/bsd-text/neqn/,$(addsuffix .o,$(EQ)))
$(TX)/eqn/.parser $(TX)/neqn/.parser: $(TX)/.source
	cd $(@D) && byacc -d e.y && mv y.tab.c e.c && mv y.tab.h e.def
	touch $@

$(B)/bsd-text/nroff/%.o: TXTFLAGS += -DVMUNIX -DNROFF
$(B)/bsd-text/troff/%.o: TXTFLAGS += -DVMUNIX
$(B)/bsd-text/neqn/%.o: TXTFLAGS += -DNEQN
$(addprefix $(B)/bsd-text/eqn/,$(addsuffix .o,$(EQ))): $(TX)/eqn/.parser
$(addprefix $(B)/bsd-text/neqn/,$(addsuffix .o,$(EQ))): $(TX)/neqn/.parser
$(B)/bsd-text/%.o: $(TX)/.source | setup
	@mkdir -p $(@D)
	$(ICC) -I$(P)/roff $(ICCFLAGS) $(TXTFLAGS) -I$(TX)/$(dir $*) -c $(TX)/$*.c -o $@

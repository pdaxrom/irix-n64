# Build the original tic on the host. Use its own generated headers and
# capability tables so that the on-disk layout matches libcurses.
TICHOST := $(D)/tic-host
TICSRC := $(wildcard $(SCR)/tic_*.c)
TICINC := $(addprefix $(SCR)/,curses_inc.h screen_extern.h compiler.h object.h)
TICCAP := $(addprefix $(GEN)/,tnames.c tinames.c tifnames.c)
TI := $(L)/terminfo
TERMS := a/ansi d/dumb v/vt100 x/xterm
all: $(D)/terminfo/.built
$(TICHOST)/tic: $(GEN)/.generated $(TICSRC) $(TICINC) $(P)/tic.patch $(P)/terminfo.mk | setup
	@mkdir -p $(@D)
	install -m 644 $(TICSRC) $(TICINC) $(SYSROOT)/sgidefs.h $(@D)
	@echo '#include <limits.h>' > $(@D)/values.h
	git apply --directory=$(@D) --whitespace=error $(P)/tic.patch
	$(CC) -std=gnu89 -fcommon -D_SGI_SOURCE -DBSD42 -D_ABIAPI=1 \
	    -include stdint.h -include time.h -I$(@D) -I$(GEN) -I$(SCR) \
	    $(@D)/tic_*.c $(TICCAP) -o $@

# special.ti supplies the generic entries inherited by ANSI terminals.
$(D)/terminfo/.built: $(TICHOST)/tic $(addprefix $(TI)/,special.ti ansi.ti dec.ti)
	@set -eu; mkdir -p $(@D); \
	tmp=$$(mktemp -d $(D)/ti.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	cat $(filter %.ti,$^) > "$$tmp/entries"; \
	TERMINFO="$$PWD/$$tmp" $< "$$tmp/entries"; \
	for t in $(TERMS); do cp -f "$$tmp/$$t" $(@D)/; done; touch $@

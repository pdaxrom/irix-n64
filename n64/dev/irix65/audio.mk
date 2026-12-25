# The source DSO is part of both systems. Only the test uses SGI examples.
INST_ROOT ?= /Volumes/Distr/IRIX/inst
DMEDIA_DEV ?= $(INST_ROOT)/IRIX/irix65x/devl/dist/dmedia_dev
AUDIO := out/audio
AL_CLIENTS ?= $(AUDIO)/bin
AL_SRC := $(AUDIO)/usr/share/src/dmedia/audio
AL_DEMOS := concert_a printdevs getrate setrate
AL_PROGRAMS := $(AL_DEMOS) alstereo
# stage.mk sets P65 and needs only the paths and installation list above.
ifndef P65
AL_FILES := $(addprefix usr/share/src/dmedia/audio/,$(addsuffix .c,$(AL_DEMOS)))

AL := $(LIB)/libaudio.so
AL_INC := n64/ip64/include
AL_HEADERS := $(AL_INC)/dmedia/audio.h $(AL_INC)/sys/hdsp.h
AL_OBJS := $(addprefix $(B)/libaudio/,port.o resource.o legacy.o)

all: $(AL)
$(B)/libaudio/%.o: $(P)/libaudio/%.c $(P)/libaudio/internal.h $(AL_HEADERS) $(P)/audio.mk | setup
	@mkdir -p $(@D)
	$(ICC) -I$(AL_INC) $(ICCFLAGS) -c $< -o $@

$(AL): $(AL_OBJS) $(P)/libaudio/exports $(LC) $(OLDLD) $(LIB)/so_locations
	$(OLDLD) -mips2 -shared -rdata_shared -check_registry $(LIB)/so_locations \
	    -T 0d2f0000 -D 0d346000 -soname libaudio.so -exports_file $(P)/libaudio/exports \
	    -o $@ $(AL_OBJS) $(LC)
	$(M)readelf -W --dyn-syms $@ | awk '$$4 == "FUNC" && $$6 == "DEFAULT" && $$7 != "UND" \
	    {print $$NF}' | LC_ALL=C sort >$(B)/libaudio/actual
	diff -u $(P)/libaudio/exports $(B)/libaudio/actual

.PHONY: audio
audio: $(addprefix $(AL_CLIENTS)/,$(AL_PROGRAMS))

$(AUDIO)/.examples: out/dev/inst $(DMEDIA_DEV).idb $(DMEDIA_DEV).src $(P)/audio.mk
	@mkdir -p $(AL_SRC)
	@set -eu; d=$$(mktemp -d $(AUDIO)/examples.XXXXXX); trap 'rm -rf "$$d"' EXIT; \
	    mkdir -p "$$d/usr/share/src/dmedia/audio"; \
	    (cd "$$d"; $(abspath $<) $(abspath $(DMEDIA_DEV)).idb $(abspath $(DMEDIA_DEV)).src $(AL_FILES)); \
	    for f in $(AL_FILES); do mv "$$d/$$f" $(AUDIO)/$$f; done; touch $@

$(addprefix $(AUDIO)/,$(addsuffix .o,$(AL_DEMOS))): $(AUDIO)/%.o: $(AUDIO)/.examples $(AL_HEADERS) $(AL_INC)/audio.h $(P)/audio.mk | setup
	$(ICC) -I$(AL_INC) $(ICCFLAGS) -c $(AL_SRC)/$*.c -o $@

$(AUDIO)/alstereo.o: n64/tests/alstereo.c $(AL_HEADERS) $(P)/audio.mk | setup
	@mkdir -p $(@D)
	$(ICC) -I$(AL_INC) $(ICCFLAGS) -c $< -o $@

$(addprefix $(AUDIO)/bin/,$(AL_PROGRAMS)): $(AUDIO)/bin/%: $(AUDIO)/%.o $(AL) $(LM) $(LC) $(START)/crt1.o $(START)/crtn.o $(P)/link.mk
	@mkdir -p $(@D)
	$(call link_o32,$@)
endif

# Compile the IRIX offline configurator with the host compiler.
# Use the Indy offline patch first, then adapt only this private source copy.
LBOOT_DIR := $(D)/lboot
LBOOT := $(LBOOT_DIR)/lboot
LBOOT_SRC := orig/irix/cmd/lboot
LBOOT_C := drivers.c error.c main.c master.c subr.c util.c tune.c elfsym.c admin.c
LBOOT_INPUT := $(LBOOT_C) lboot.h mkboot.h boothdr.h tune.h mkboot.y xmkboot.l
HOSTCC ?= $(CC)
PKG_CONFIG ?= pkg-config
FLEX ?= flex
BISON ?= bison
# The o32 compiler treats plain char as unsigned (notably cpuipl[]).
LBOOT_CFLAGS := -O2 -std=gnu89 -funsigned-char -D__my_yyerror -Wno-parentheses \
    -Wno-deprecated-declarations -Werror=implicit-function-declaration

.PHONY: lboot
lboot: $(LBOOT)

$(LBOOT): $(addprefix $(LBOOT_SRC)/,$(LBOOT_INPUT)) n64/common/lboot.patch \
    n64/lboot/darwin.patch n64/lboot/darwin.h n64/lboot/host.mk $(LBOOT_PATCH)
	@$(PKG_CONFIG) --exists libelf || { echo 'lboot requires pkg-config and libelf development headers.' >&2; exit 1; }
	mkdir -p $(LBOOT_DIR)
	cp -f $(addprefix $(LBOOT_SRC)/,$(LBOOT_INPUT)) $(LBOOT_DIR)/
	cd $(LBOOT_DIR) && chmod u+w $(LBOOT_INPUT)
	git apply -p4 --whitespace=nowarn --directory=$(LBOOT_DIR) n64/common/lboot.patch
	git apply --whitespace=nowarn --directory=$(LBOOT_DIR) n64/lboot/darwin.patch
	$(if $(LBOOT_PATCH),git apply --whitespace=nowarn --directory=$(LBOOT_DIR) $(LBOOT_PATCH))
	cd $(LBOOT_DIR) && $(FLEX) --noyywrap --yylineno -o xmkboot.c xmkboot.l
	cd $(LBOOT_DIR) && $(BISON) -y -o y.tab.c mkboot.y
	$(HOSTCC) $(LBOOT_CFLAGS) $(HOST_CFLAGS) -In64/lboot -I$(LBOOT_DIR) \
	    $$($(PKG_CONFIG) --cflags libelf) $(addprefix $(LBOOT_DIR)/,y.tab.c $(LBOOT_C)) \
	    $$($(PKG_CONFIG) --libs libelf) -o $@

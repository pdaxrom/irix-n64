# IRIX make dispatches #!smake makefiles to the System V mode of pmake.
# Use local jobs and libc malloc on IP64. Global jobs need a ulocks arena.
PMAKE := $(C)/pmake
all: $(D)/rules/releasedefs

$(D)/rules/releasedefs: orig/eoe/include/makerules/releasedefs $(P)/releasedefs.patch
	@mkdir -p $(@D)
	install -m 644 $< $@
	git apply --directory=$(@D) --whitespace=error $(P)/releasedefs.patch

PMAKE_SRC := $(foreach d,src lib/lst lib/sprite,$(wildcard $(PMAKE)/$(d)/*.c))
PMAKE_OBJ := $(patsubst $(C)/%.c,$(B)/%.o,$(PMAKE_SRC))
PMAKE_HDR := $(foreach d,src lib/lst lib/include,$(wildcard $(PMAKE)/$(d)/*.h))
$(T)/pmake: $(PMAKE_OBJ)
$(PMAKE_OBJ): $(P)/pmake.mk $(PMAKE_HDR)
$(PMAKE_OBJ): EXTRA := -signed -cckr -common -D_BSD_SIGNALS -I$(PMAKE)/src -I$(PMAKE)/lib/include -I$(PMAKE)/lib/lst
# The upstream liblst Makefile requires lstInit to be built without optimization.
$(B)/pmake/lib/lst/lstInit.o: EXTRA += -O0

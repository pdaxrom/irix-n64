# Invoking the IDO 7.1 uld binary as old_ld selects the o32 ELF linker.
# Give only this binary a host fcntl adapter for its so_locations file.
# Preserve the original recompiler checkout and its normal tools.
OLDLD := $(D)/host/old_ld
IDO_OBJ := $(IDO_REPO)/build/7.1
$(OLDLD): $(P)/old-ld.patch $(P)/startup.mk $(IDO_REPO)/build/.ip64-compiler
	@mkdir -p $(@D)
	install -m 644 $(IDO_REPO)/libc_impl.c $(@D)
	git apply --directory=$(@D) --whitespace=error $(P)/old-ld.patch
	$(CC) -std=c11 -O0 -fno-strict-aliasing -Wno-deprecated-declarations \
	    -I$(IDO_REPO) -DIDO71 $(@D)/libc_impl.c $(IDO_OBJ)/uld.o $(IDO_OBJ)/version_info.o -lm -o $@

# Preserve the MIPS symbolic headers expected by the guest linker.
CSU := orig/irix/lib/libc/src/csu
START := $(D)/crt
$(START)/crt1text.o: ASDEFS := -DCRT0
$(START)/%.o: $(CSU)/%.s $(P)/startup.mk | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -xgot $(ASDEFS) -c $< -o $@
$(D)/host/crtinit: $(P)/crtinit.c
	@mkdir -p $(@D)
	$(CC) -std=c99 -Wall -Wextra $< -o $@
$(START)/init.o: $(START)/crt1tinit.o $(D)/host/crtinit
	$(D)/host/crtinit < $< > $@
$(START)/crt1.o: $(START)/crt1text.o $(START)/init.o $(OLDLD)
	$(OLDLD) -mips2 -r -u __xpg4 -u _DYNAMIC_LINK -o $@ $(filter %.o,$^)
$(START)/crtn.o: $(START)/crtninit.o $(OLDLD)
	$(OLDLD) -mips2 -r -o $@ $<

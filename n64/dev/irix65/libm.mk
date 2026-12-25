# SGI's Open64 scalar math sources. Fetch only osprey/libm.
OPEN64 := out/open64-libm
OPEN64_REV := a3561b48d1e3de218a0857659762b6570706a75d
OM := $(OPEN64)/osprey/libm
LM := $(LIB)/libm.so
LMOBJ := $(B)/libm
$(OPEN64)/.ip64-$(OPEN64_REV):
	@set -eu; if ! test -d $(OPEN64)/.git; then \
	    git init -q $(OPEN64); \
	    git -C $(OPEN64) remote add origin https://github.com/open64-compiler/open64.git; \
	fi; \
	cd $(OPEN64); \
	if ! git cat-file -e $(OPEN64_REV)^{commit} 2>/dev/null; then \
	    git -c protocol.version=2 fetch --depth=1 --filter=blob:none --no-tags origin $(OPEN64_REV); \
	fi; \
	git sparse-checkout set --no-cone '/osprey/libm/'; \
	git checkout --detach $(OPEN64_REV); \
	test "$$(git rev-parse HEAD)" = $(OPEN64_REV); touch $(@F)

# Explicit lists also work on the first build, before the checkout exists.
LM_COMMON := atan2ftab atan2tab cabs cabsf drem expftab exptab fmod logftab logtab powtab
LM_MIPS := acos acosf asin asinf atan atan2 atan2f atanf cos cosf erf exp expf \
           expm1 expm1f fmodf hypot hypotf j0 j1 jn lgamma lgammatab log log10 \
           log10f log1p log1pf logf pow powf sin sincos sinf sinh sinhf sinhtab \
           tan tanf tanh tanhf
LM_SRC := $(addsuffix .c,$(LM_COMMON) $(addprefix mips/,$(LM_MIPS)))
LM_OBJS := $(addprefix $(LMOBJ)/,$(LM_SRC:.c=.o) compat.o o32.o libm_vals.o)
$(addprefix $(OM)/,$(LM_SRC) libm.h complex.h): $(OPEN64)/.ip64-$(OPEN64_REV)
$(LM_OBJS): $(P)/libm.mk | setup
$(LMOBJ)/%.o: $(OM)/%.c $(OM)/libm.h $(OM)/complex.h
	@mkdir -p $(@D)
	$(ICC) -I$(OM) $(ICCFLAGS) -DPIC -D_IP_NAN_SETS_ERRNO -D_HDW_SQRT -c $< -o $@
$(LMOBJ)/compat.o: $(P)/libm-compat.c
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@
$(LMOBJ)/o32.o: $(P)/libm-o32.s
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@
$(LMOBJ)/libm_vals.o: orig/irix/lib/libtoolroot/src/libm_vals.s
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -c $< -o $@

# Keep .mdebug for IDO's native old_ld. The o32 SGI library exports 190
# symbols. The four hidden implementation details in its dynsym are private.
$(LM): $(LM_OBJS) $(P)/libm.abi $(LC) $(OLDLD) $(LIB)/so_locations
	cut -d' ' -f1 $(P)/libm.abi >$(LMOBJ)/exports
	$(OLDLD) -mips2 -shared -rdata_shared -check_registry $(LIB)/so_locations \
	    -T 0f840000 -D 0f888000 -soname libm.so -exports_file $(LMOBJ)/exports \
	    -o $@ $(LM_OBJS) $(LC)
	$(M)readelf -W --dyn-syms $@ | awk '$$4 ~ /^(FUNC|OBJECT)$$/ && $$6 == "DEFAULT" && $$7 != "UND" \
	    {print $$NF, $$4, $$5}' | LC_ALL=C sort >$(LMOBJ)/actual.abi
	diff -u $(P)/libm.abi $(LMOBJ)/actual.abi
all: $(LM)

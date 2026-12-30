# Independent of the installed guest toolchain. Use the SGI ELF mapper
# and the same IRIX headers as libc, without linking any startup library.
RLD := $(D)/rld
RLD_SRC := $(P)/rld
RLD_FLAGS := $(filter-out -KPIC -O1,$(ICCFLAGS)) -non_shared -G 0 -O2
RLD_OBJS := $(addprefix $(RLD)/,entry.o rld.o elfmap.o)
all: $(RLD)/rld
$(RLD_OBJS): $(RLD_SRC)/build.mk | setup
	@mkdir -p $(@D)
	$(ICC) $(RLD_FLAGS) $(EXTRA) -c $(filter %.c %.s,$^) -o $@
$(RLD)/entry.o: $(RLD_SRC)/entry.s
$(RLD)/rld.o: $(RLD_SRC)/rld.c
$(RLD)/elfmap.o: $(CS)/rld/elfmap.c $(D)/include/cmplrs/host.h
$(RLD)/elfmap.o: EXTRA := -I$(CL)/inc -DLIBC_ELFMAP -D_SGI_COMPILING_LIBC
$(RLD)/rld: $(RLD_OBJS) $(RLD_SRC)/layout.ld
	$(IRIX_LD) -EB -m elf32bsmip -static -G 0 -z max-page-size=4096 \
	    -T $(RLD_SRC)/layout.ld -o $@.elf $(RLD_OBJS)
	$(M)strip -o $@ $@.elf

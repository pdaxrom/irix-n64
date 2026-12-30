# A bare-metal N64 linker may lack the IRIX o32 emulation. Build only
# the extra linker, leaving the cross-toolchain used by the kernel alone.
ifndef IRIX_LD
ifneq ($(shell $(M)ld -V 2>/dev/null | grep -w elf32bsmip),)
IRIX_LD := $(M)ld
else
BINUTILS_ARCHIVE ?= $(firstword $(wildcard /usr/src/binutils/binutils-*.tar.*))
IRIX_LD := out/host/binutils/ld/ld-new
setup: $(IRIX_LD)
$(IRIX_LD): n64/dev/irix65/link.mk $(BINUTILS_ARCHIVE)
	@test -f "$(BINUTILS_ARCHIVE)" || { echo 'Need elf32bsmip. Install binutils-source, set BINUTILS_ARCHIVE, or set IRIX_LD.' >&2; exit 1; }
	mkdir -p out/host/binutils/src
	tar -xf "$(BINUTILS_ARCHIVE)" --strip-components=1 -C out/host/binutils/src
	cd out/host/binutils && ./src/configure --target=mips64-elf --enable-targets=mips64-sgi-irix6 \
	    --disable-gdb --disable-gprof --disable-gprofng --disable-gas --disable-binutils \
	    --disable-sim --disable-werror --disable-nls --without-zstd
	$(MAKE) -C out/host/binutils MAKEINFO=true all-ld
	$@ -V | grep -w elf32bsmip
endif
endif

# Keep both sets of commands on the same o32 startup and shared runtime.
define link_o32
$(IRIX_LD) -m elf32bsmip -EB -dynamic-linker /lib/libc.so.1 -e __start -T n64/dev/irix65/start.ld \
    -o $(1) $(START)/crt1.o $(filter-out $(START)/%,$(filter %.o,$^)) --as-needed \
    $(LDFLAGS65) $(filter %.so,$^) $(LC) $(START)/crtn.o
endef

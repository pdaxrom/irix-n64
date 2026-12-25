# Keep both sets of commands on the same o32 startup and shared runtime.
define link_o32
$(M)ld -m elf32bsmip -EB -dynamic-linker /lib/libc.so.1 -e __start -T n64/dev/irix65/start.ld \
    -o $(1) $(START)/crt1.o $(filter-out $(START)/%,$(filter %.o,$^)) --as-needed \
    $(LDFLAGS65) $(filter %.so,$^) $(LC) $(START)/crtn.o
endef

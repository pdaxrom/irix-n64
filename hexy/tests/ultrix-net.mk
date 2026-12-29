# Augment a separate source-built RAM root with one isolated UDP client.
include $(ULTRIX_DIR)/Makefile
PROGRAMS += udpcheck
$(WORKSPACE)/build/rootfs/rootfs.img: $(USERLAND)/udpcheck/udpcheck
$(USERLAND)/udpcheck/udpcheck: $(LIBC) $(CRT0) $(LIBGCC) $(TEST_DIR)/ultrix-udp.c
	mkdir -p $(@D)
	$(MAKE) -C $(@D) -f $(PORT)/userland-vars.mk -f $(PORT)/userland-rules.mk \
	  PORT=$(PORT) WORKSPACE=$(WORKSPACE) SOURCE_TREE=$(SRC) CROSS=$(CROSS) \
	  UTILITY_SOURCE=$(TEST_DIR) AOUT=udpcheck OBJS=ultrix-udp.o

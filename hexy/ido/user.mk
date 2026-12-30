# Standard SGI /bin/su is the last exec performed by sulogin.
include n64/dev/irix65/Makefile
$(T)/su: $(B)/su/su.o $(B)/libcmd/src/deflt.o $(B)/libiaf/src/ia.o $(LIB)/libcrypt.so

# Keep the IP63 commands separate from the IP64 SDK tools.
HXBIN := out/ip63/bin
HXOBJ := out/ip63/user
$(HXOBJ)/hxupdate.o: hexy/rescue/update.c hexy/rescue/io.h | setup
	@mkdir -p $(@D)
	$(ICC) $(filter-out -O1,$(ICCFLAGS)) -O2 -c $< -o $@
$(HXBIN)/hxupdate: $(HXOBJ)/hxupdate.o $(P)/start.ld $(P)/link.mk $(LIB)/libgen.so $(LIB)/libw.so $(START)/crt1.o $(START)/crtn.o
	@mkdir -p $(@D)
	$(call link_o32,$@.elf)
	$(M)strip -o $@ $@.elf
$(HXOBJ)/hinv.c: orig/irix/cmd/hinv/hinv.c hexy/user/hinv.sed
	@mkdir -p $(@D)
	sed -f hexy/user/hinv.sed $< > $@
	grep -q '^main(argc,argv)' $@
$(HXOBJ)/hinv.o: $(HXOBJ)/hinv.c hexy/user/display.h hexy/ip63/hx.h | setup
	$(ICC) $(ICCFLAGS) -Ihexy/user -Ihexy/ip63 -c $< -o $@
$(HXOBJ)/aiinfo.o: n64/user/aiinfo.c $(AL_HEADERS) | setup
	@mkdir -p $(@D)
	$(ICC) -I$(AL_INC) $(ICCFLAGS) -c $< -o $@
$(HXBIN)/hinv: $(HXOBJ)/aiinfo.o
$(HXOBJ)/hxmix.o: EXTRA := -DMIX_BOOT
$(HXOBJ)/hxnetcheck.o: EXTRA := -DMIX_BOOT -DNET_CHECK
$(HXOBJ)/hxstream.o: EXTRA := -DMIX_BOOT -DTE_STREAM
$(HXOBJ)/hxrate.o: EXTRA := -DMIX_BOOT -DTE_STREAM -DTE_RATE_SLOW
$(HXOBJ)/hxalloc.o: EXTRA := -DMIX_BOOT -DTE_ALLOC_TEST
$(HXOBJ)/hxidomix.o: EXTRA := -DMIX_BOOT -DTE_RING_TEST -DTE_IDO_LOAD
$(HXOBJ)/hxidoload.o: EXTRA := -DMIX_BOOT -DTE_DMA_TEST -DTE_IDO_LOAD
$(HXOBJ)/hxservices.o: EXTRA := -DMIX_BOOT -DTE_SERVICES
$(HXOBJ)/hxdmacheck.o: EXTRA := -DMIX_BOOT -DTE_DMA_TEST
$(HXOBJ)/hxbursts.o: EXTRA := -DMIX_BOOT -DTE_DMA_TEST -DTE_ONLY_BURSTS
$(HXOBJ)/hxsoak.o: EXTRA := -DMIX_BOOT -DTE_DMA_TEST -DTE_ONLY_SOAK
$(HXOBJ)/hxringcheck.o: EXTRA := -DMIX_BOOT -DTE_RING_TEST
$(HXOBJ)/hxtecheck.o: EXTRA := -DMIX_BOOT -DNET_CHECK -DTE_REGRESS
$(HXOBJ)/hxcheck.o $(HXOBJ)/hxmix.o $(HXOBJ)/hxnetcheck.o $(HXOBJ)/hxtecheck.o $(HXOBJ)/hxringcheck.o $(HXOBJ)/hxdmacheck.o $(HXOBJ)/hxservices.o $(HXOBJ)/hxidoload.o $(HXOBJ)/hxidomix.o $(HXOBJ)/hxalloc.o $(HXOBJ)/hxstream.o $(HXOBJ)/hxrate.o $(HXOBJ)/hxbursts.o $(HXOBJ)/hxsoak.o: hexy/user/hxcheck.c hexy/ip63/hx.h | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -Ihexy/ip63 -D_BSD_TIME $(EXTRA) -c $< -o $@
$(HXBIN)/hinv $(HXBIN)/hxcheck $(HXBIN)/hxmix $(HXBIN)/hxnetcheck $(HXBIN)/hxtecheck $(HXBIN)/hxringcheck $(HXBIN)/hxdmacheck $(HXBIN)/hxservices $(HXBIN)/hxidoload $(HXBIN)/hxidomix $(HXBIN)/hxalloc $(HXBIN)/hxstream $(HXBIN)/hxrate $(HXBIN)/hxbursts $(HXBIN)/hxsoak: $(HXBIN)/%: $(HXOBJ)/%.o $(P)/start.ld $(P)/link.mk $(LIB)/libgen.so $(LIB)/libw.so $(START)/crt1.o $(START)/crtn.o
	@mkdir -p $(@D)
	$(call link_o32,$@.elf)
	$(M)strip -o $@ $@.elf

# Standard SGI /bin/su is the last exec performed by sulogin.
include n64/dev/irix65/Makefile
$(T)/su: $(B)/su/su.o $(B)/libcmd/src/deflt.o $(B)/libiaf/src/ia.o $(LIB)/libcrypt.so

# Keep the IP63 commands separate from the IP64 SDK tools.
HXBIN := out/ip63/bin
HXOBJ := out/ip63/user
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
$(HXOBJ)/hxringcheck.o: EXTRA := -DMIX_BOOT -DTE_RING_TEST
$(HXOBJ)/hxtecheck.o: EXTRA := -DMIX_BOOT -DNET_CHECK -DTE_REGRESS
$(HXOBJ)/hxcheck.o $(HXOBJ)/hxmix.o $(HXOBJ)/hxnetcheck.o $(HXOBJ)/hxtecheck.o $(HXOBJ)/hxringcheck.o: hexy/user/hxcheck.c hexy/ip63/hx.h | setup
	@mkdir -p $(@D)
	$(ICC) $(ICCFLAGS) -Ihexy/ip63 -D_BSD_TIME $(EXTRA) -c $< -o $@
$(HXBIN)/hinv $(HXBIN)/hxcheck $(HXBIN)/hxmix $(HXBIN)/hxnetcheck $(HXBIN)/hxtecheck $(HXBIN)/hxringcheck: $(HXBIN)/%: $(HXOBJ)/%.o $(P)/start.ld $(P)/link.mk $(LIB)/libgen.so $(LIB)/libw.so $(START)/crt1.o $(START)/crtn.o
	@mkdir -p $(@D)
	$(call link_o32,$@.elf)
	$(M)strip -o $@ $@.elf

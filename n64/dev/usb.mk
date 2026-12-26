# Additional payload for a raw 512 MiB EFS USB partition.
include $(P65)/full-tools.mk
KIT_ISO ?= $(INST_ROOT)/ISOs/n64kit52.iso
KIT_ARCHIVE ?= $(MEDIA)/kit52/n64kit52.tgz
TEXT65 := $(BUILD65)/bsd-text/roff-lib
EQNCHAR ?= /Volumes/Distr/IRIX/src/ultrix42-src/usr/pub/eqnchar
USB_STAGE := $(D)/usb-extra
USB_BIN := $(filter-out inst,$(FULL_TOOLS))
USB_AWF := common dev.dumb mac.man mac.ms pass1 pass2.base pass2.man pass2.ms pass3

$(MEDIA)/kit52/n64kit52.tgz: $(KIT_ISO)
	@mkdir -p $(@D)
	@set -eu; umask 077; tmp=$@.$$$$; trap 'rm -f "$$tmp"' EXIT; \
	    isoinfo -i "$<" -J -x /sgi/n64kit52.tgz >"$$tmp"; gzip -t "$$tmp"; mv "$$tmp" $@

$(USB_STAGE)/inst: $(P65)/inst.c n64/dev/product.h
	@mkdir -p $(@D)
	$(CC) -Wall -Wextra -std=gnu99 -O2 -DIP64_STAGE $< -o $@

# Use the same distribution reader on both sides. Keep the generated
# tree out of the target filesystem until every member has verified.
USB_MAN := c_dev.man.c c_dev.man.copt c_dev.man.util compiler_dev.man compiler_eoe.man
USB_DOCS := $(foreach p,c_dev compiler_dev compiler_eoe,$(addprefix $(DEV_MEDIA)/,$(p) $(p).idb $(p).man))
$(USB_STAGE)/sdk.stamp: $(USB_STAGE)/inst $(OS_FILES) $(USB_DOCS) $(KIT_ARCHIVE) n64/dev/usb.mk
	@set -eu; umask 077; tmp=$$(mktemp -d $(@D)/sdk.XXXXXX); trap 'rm -rf "$$tmp"' EXIT; \
	    mkdir -p "$$tmp/root/usr/local"; \
	    SOURCE_DATE_EPOCH=$(EPOCH) $< -r "$$tmp/root" -f $(MEDIA)/os ultra.dev; \
	    for part in $(USB_MAN); do \
	        SOURCE_DATE_EPOCH=$(EPOCH) $< -r "$$tmp/root" -f $(DEV_MEDIA) "$$part"; \
	    done; \
	    tar -xzf "$(KIT_ARCHIVE)" -C "$$tmp/root/usr/local" \
	        --exclude='*/niff/nvfview/nvf2bin' --exclude='*/niff/nifftools/nt2nb' \
	        --exclude='*/niff/nifftools/checknb2' --exclude='*/niff/niffapi/libnis.a' \
	        --exclude='*/misc/slide_v1.11/sliencl11' \
	        --exclude='*.exe'; \
	    if test -d $(@D)/sdk; then mv $(@D)/sdk "$$tmp/old"; fi; \
	    mv "$$tmp/root" $(@D)/sdk; touch $@

image: $(USB_STAGE)/sdk.stamp $(EQNCHAR)
ifeq ($(DISK),test)
# A genuine optional package for exercising post-boot installation.
USB_DIST := $(addprefix $(DEV_MEDIA)/,c_dev c_dev.idb c_dev.man)
usb_fixture = mkdir sdk/dist; cp $(abspath $(USB_DIST)) sdk/dist/;
endif

# Preserve the installed IP64 headers and the compiler's own versions.
define install_usb
cp -R "$(abspath $(USB_STAGE))/sdk/." .; \
kit=usr/local/n64kit/niff; \
cp $(BIN65)/niff $$kit/nifftools/nt2nb; \
ln -s nt2nb $$kit/nifftools/checknb2; \
ln -s ../nifftools/nt2nb $$kit/nvfview/nvf2bin; \
cp $(addprefix $(BIN65)/,$(USB_BIN)) usr/bin/; \
cp $(BIN65)/inst usr/sbin/; \
ln -s man usr/bin/whatis; ln -s man usr/bin/apropos; \
ln -s ../../sbin/gzip usr/bin/zcat; ln -s ../../sbin/gzip usr/bin/pcat; \
mkdir -p usr/share/man usr/share/catman usr/lib/awf usr/lib/tmac usr/lib/term usr/lib/font usr/lib/me usr/lib/ms usr/pub; \
cp $(BIN65)/manwhat $(BIN65)/getcatNAME usr/lib/; \
cp $(CMD65)/man/makewhatis.sh usr/lib/makewhatis; \
cp $(CMD65)/man/awf usr/bin/awf; chmod 755 usr/bin/awf usr/lib/makewhatis; \
cp $(addprefix $(CMD65)/man/,$(USB_AWF)) usr/lib/awf/; \
cp $(TEXT65)/term/tab* usr/lib/term/; cp $(TEXT65)/font/ft* usr/lib/font/; \
cp "$(abspath $(EQNCHAR))" usr/pub/eqnchar; \
cp $(TEXT65)/tmac/tmac.* usr/lib/tmac/; \
cp $(TEXT65)/me/*.me usr/lib/me/; cp $(TEXT65)/ms/s.* usr/lib/ms/; \
chmod 644 usr/pub/eqnchar usr/lib/term/tab* usr/lib/font/ft* usr/lib/tmac/tmac.* usr/lib/me/*.me usr/lib/ms/s.*; \
cp $(CURDIR)/orig/eoe/include/makerules/*defs $(CURDIR)/orig/eoe/include/makerules/*rules usr/include/make/; \
dest=$$PWD/usr/share/man; \
(cd "$(CURDIR)" && sh $(P65)/manuals "$$dest"); \
for item in "orig/irix/kern sys ksys" "orig/irix/kern/bsd ." "orig/eoe/include ." "out/irix-gcc/65/usr/include ."; do \
    set -- $$item; src=$$1; shift; \
    (cd "$(CURDIR)/$$src"; find "$$@" -type f \( -name '*.h' -o -name '*.i' -o -name '*.s' \) -print >"$$dest/headers"); \
    tar -cf "$$dest/headers.tar" -C "$(CURDIR)/$$src" -T "$$dest/headers"; \
    tar -xkf "$$dest/headers.tar" -C usr/include; \
done; \
rm -f "$$dest/headers" "$$dest/headers.tar"; \
$(usb_fixture)
endef

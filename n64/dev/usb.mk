# Additional payload for the 1 GiB USB partition.
include $(P65)/full-tools.mk
KIT_ISO ?= $(INST_ROOT)/ISOs/n64kit52.iso
KIT_ARCHIVE ?= $(MEDIA)/kit52/n64kit52.tgz
TEXT65 := $(BUILD65)/bsd-text/roff-lib
EQNCHAR ?= /Volumes/Distr/IRIX/src/ultrix42-src/usr/pub/eqnchar
USB_STAGE := $(D)/usb-extra
USB_BIN := $(filter-out inst,$(FULL_TOOLS))
USB_AWF := common dev.dumb mac.man mac.ms pass1 pass2.base pass2.man pass2.ms pass3

# Use the o32 EDG front end with the existing IDO driver and ucode tools.
# The stock CC symlink selects the n32 driver wrapper.
CXX_DIST := $(MEDIA)/cxx
CXX_DEV := $(addprefix $(CXX_DIST)/c++_dev.,idb hdr sw)
CXX_FE := $(addprefix $(CXX_DIST)/c++_fe.,idb sw)
$(CXX_DEV): $(CXX_DIST)/%: $(CXX_DEV_DIST)/%
$(CXX_FE): $(CXX_DIST)/%: $(MIPSPRO73)/%
$(CXX_DEV) $(CXX_FE):
	@mkdir -p $(@D)
	@cp "$<" "$@.tmp" && mv "$@.tmp" "$@"
image: $(CXX_DEV) $(CXX_FE)

define install_cxx
mkdir -p usr/include/CC/deprecated usr/include/cmplrs usr/lib/DCC usr/lib/c++; \
load ido71/c++_eoe sw usr/lib/libC.so.1 usr/lib/libCsup.so; \
ln -s libC.so.1 usr/lib/libC.so; \
load cxx/c++_fe sw usr/lib/DCC/edgcpfe usr/lib/DCC/edgcpfe.eh; \
load cxx/c++_dev sw $(addprefix usr/lib/,DCC/delta_init.o c++/c++patch c++init.o c++init_eh.o libC.a libCsup.a libcomplex.a); \
load cxx/c++_dev hdr $$(awk '$$1=="f" && $$7=="c++_dev.hdr.lib" {print $$5}' "$(abspath $(CXX_DIST))/c++_dev.idb"); \
for tool in CC DCC NCC; do ln -s ../lib/driver usr/bin/$$tool; done; \
ln -s driver usr/lib/CC; \
for tool in as0 as1 ugen uopt ld; do ln -s ../$$tool usr/lib/DCC/$$tool; done; \
ln -s ../c++/c++patch usr/lib/DCC/c++patch;
endef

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

# In 2.0L flt2c's parsetree the no-texture path skips initialization
# of the local texture index, then publishes it to texture_index. Use
# two spare nops on that path for "li t4,-1" and "sw t4,232(sp)".
# Only touch a staged copy of the known o32 executable.
$(USB_STAGE)/flt2c: $(USB_STAGE)/sdk.stamp
	@set -eu; src=$(@D)/sdk/usr/sbin/flt2c; \
	    echo '47819294d950e901e4350fb0997454f150872e1eadb6e0b53d836e41d35638c6  '$$src | shasum -a 256 -c -; \
	    install -m 755 $$src $@.tmp; \
	    printf '\044\014\377\377' | dd of=$@.tmp bs=4 seek=$$((0x60c0 / 4)) conv=notrunc; \
	    printf '\257\254\000\350' | dd of=$@.tmp bs=4 seek=$$((0x60c8 / 4)) conv=notrunc; \
	    mv $@.tmp $@

image: $(USB_STAGE)/flt2c $(EQNCHAR)
ifeq ($(DISK),test)
# A genuine optional package for exercising post-boot installation.
USB_DIST := $(addprefix $(DEV_MEDIA)/,c_dev c_dev.idb c_dev.man)
usb_fixture = mkdir sdk/dist; cp $(abspath $(USB_DIST)) sdk/dist/;
endif

# Preserve the installed IP64 headers and the compiler's own versions.
define install_usb
$(install_cxx) \
cp -R "$(abspath $(USB_STAGE))/sdk/." .; \
install -m 755 "$(abspath $(USB_STAGE))/flt2c" usr/sbin/flt2c; \
kit=usr/local/n64kit/niff; \
cp $(BIN65)/niff $$kit/nifftools/nt2nb; \
ln -s nt2nb $$kit/nifftools/checknb2; \
ln -s ../nifftools/nt2nb $$kit/nvfview/nvf2bin; \
cp $(addprefix $(BIN65)/,$(USB_BIN)) usr/bin/; \
ln -s ../bin/perl usr/sbin/perl; \
cp $(CMD65)/file/magic etc/magic; \
mkdir -p usr/include/gl; cp $(CURDIR)/$(P65)/image.h usr/include/gl/image.h; \
cp $(LIB65)/libimage.a usr/lib/; \
ln -s imgsize usr/bin/subimg; ln -s imgsize usr/bin/toppm; \
install -m 755 $(CURDIR)/$(P65)/makemask usr/sbin/makemask; \
install -m 755 $(CURDIR)/$(P65)/check-demos sdk/check-demos; \
ln -s ../sbin/makemask usr/bin/makemask; \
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
dest=$$PWD/usr/share/man; \
(cd "$(CURDIR)" && sh $(P65)/manuals "$$dest"); \
for item in "orig/irix/kern sys ksys" "orig/irix/kern/bsd ." "orig/eoe/include ." "out/irix-gcc/65/usr/include ."; do \
    set -- $$item; src=$$1; shift; \
    (cd "$(CURDIR)/$$src"; find "$$@" -type f \( -name '*.h' -o -name '*.i' -o -name '*.s' \) -print >"$$dest/headers"); \
    tar -cf "$$dest/headers.tar" -C "$(CURDIR)/$$src" -T "$$dest/headers"; \
    tar $(if $(filter Linux,$(HOST_OS)),--skip-old-files,-k) -xf "$$dest/headers.tar" -C usr/include; \
done; \
rm -f "$$dest/headers" "$$dest/headers.tar"; \
$(usb_fixture)
endef

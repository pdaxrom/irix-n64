include n64/host.mk
# The recompiler distribution does not contain the compiler_dev headers.
# Fetch the actual LFS objects and check them against the pinned pointers.
IDO_HEADERS ?= 62
ifneq ($(IDO_HEADERS),62)
ifneq ($(IDO_HEADERS),65)
$(error IDO_HEADERS must be 62 or 65)
endif
endif
IDO_REPO := out/ido-static-recomp
IDO_REV := e413af17ebc40fae540b80e3fbdb89e41bbc66f0
IDO_BIN ?= $(IDO_REPO)/build/7.1/out
IDO_PARTS := cc acpp cfe ugen uopt umerge ujoin uld usplit as0 as1
ICC := $(IDO_BIN)/cc
SDK_REV := 2aa3421b4b4b9f8962cdd864243d82d7a458fcff
SHA62 := eef70c23990225267190b252e805ee57e921177f75fea7f4b32f65f77de3b0e7
SHA65 := c75fcf5fb18f36f5ae50f6aeee47fe18d78420cb38c3889148d1f160da29ac36
SDK := out/irix-gcc
ARCHIVE := irix$(IDO_HEADERS)-dev.tar.xz
SYSROOT := $(SDK)/$(IDO_HEADERS)/usr/include
# GNU tar matches the leading ./ in the 6.2 archive literally.
SDK_PREFIX := $(if $(filter 62,$(IDO_HEADERS)),./)

$(IDO_REPO)/Makefile:
	git init -q $(IDO_REPO)
	git -C $(IDO_REPO) fetch --depth=1 https://github.com/decompals/ido-static-recomp.git $(IDO_REV)
	git -C $(IDO_REPO) checkout --detach FETCH_HEAD

ifeq ($(IDO_BIN),$(IDO_REPO)/build/7.1/out)
$(IDO_REPO)/build/.ip64-compiler: $(IDO_REPO)/Makefile
	test "$$(git -C $(IDO_REPO) rev-parse HEAD)" = $(IDO_REV)
	# Apple's make 3.81 and current gmake use different jobserver protocols.
	MAKEFLAGS= MFLAGS= $(GMAKE) -C $(IDO_REPO) setup
	MAKEFLAGS= MFLAGS= $(GMAKE) -C $(IDO_REPO) VERSION=7.1 IDO_TC="$(IDO_PARTS)" OPTFLAGS=-O0
	touch $@
setup: $(IDO_REPO)/build/.ip64-compiler
else
setup: $(ICC)
endif

$(SDK)/$(ARCHIVE):
	mkdir -p $(SDK)
	curl --fail --location --retry 2 https://media.githubusercontent.com/media/pdaxrom/irix-gcc/$(SDK_REV)/files/$(ARCHIVE) -o $@.tmp
	echo "$(SHA$(IDO_HEADERS))  $@.tmp" | shasum -a 256 -c -
	mv $@.tmp $@

$(SDK)/$(IDO_HEADERS)/.headers: $(SDK)/$(ARCHIVE)
	echo "$(SHA$(IDO_HEADERS))  $<" | shasum -a 256 -c -
	mkdir -p $(@D)
	@test ! -d $(SYSROOT) || chmod -R u+w $(SYSROOT)
	tar -xf $< -C $(@D) $(SDK_PREFIX)usr/include
	@for h in values stdarg inttypes elf sys/elf sys/mips/elf sys/elftypes sym symconst filehdr scnhdr aouthdr reloc; do \
	    test -s "$(SYSROOT)/$$h.h" || { echo "Missing $$h.h"; exit 1; }; done
	touch $@

.PHONY: setup
setup: $(SDK)/$(IDO_HEADERS)/.headers
	@for p in $(IDO_PARTS); do test -x "$(IDO_BIN)/$$p" || { echo "Missing $(IDO_BIN)/$$p"; exit 1; }; done

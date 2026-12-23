# The SGI Freeware source distribution is separate from the IRIX base tree.
NTP_VERSION := 4.1.1b
NTP_TAR := ntp-$(NTP_VERSION).tar.bz2
NTP_URL := https://ftp.zx.net.nz/pub/archive/sgi-freeware/source/ntp/$(NTP_TAR)
NTP_SHA := 9697adb7ef222a3fc5608bda06581b2f3df7c224b4d32a6358766fbc095c4748
NTP_SRC := $(D)/ntp-$(NTP_VERSION)
NTP_CFG := n64/user/ntpdate
NTP_RULES := $(NTP_CFG)/Makefile $(NTP_CFG)/config.h $(RULES)
NTP_LIB := a_md5encrypt atolfp authkeys authreadkeys authusekey decodenetnum \
    dofptoa dolfptoa emalloc fptoa getopt humandate lib_strbuf machines md5c \
    mfptoa msyslog numtoa prettydate recvbuff snprintf syssignal systime tstotv
NTP_OBJECTS := $(addprefix $(NTP_SRC)/libntp/,$(addsuffix .o,$(NTP_LIB))) \
    $(NTP_SRC)/ntpdate/ntpdate.o $(NTP_SRC)/ntpdate/version.o

.PHONY: ntpdate
ntpdate: $(D)/ntpdate

out/$(NTP_TAR): | $(D)
	curl --fail --location --retry 2 $(NTP_URL) -o $@.tmp
	echo "$(NTP_SHA)  $@.tmp" | shasum -a 256 -c -
	mv $@.tmp $@

$(NTP_SRC)/.stage: out/$(NTP_TAR) $(NTP_CFG)/Makefile | $(D)
	echo "$(NTP_SHA)  $<" | shasum -a 256 -c -
	tar -xjf $< -C $(D)
	touch $@

# Supply a reproducible version string in place of mkver's build timestamp.
$(NTP_SRC)/ntpdate/version.c: $(NTP_SRC)/.stage
	echo 'const char *Version = "ntpdate $(NTP_VERSION) IP64";' > $@

$(NTP_SRC)/ntpdate/version.o: $(NTP_SRC)/ntpdate/version.c
$(NTP_OBJECTS): $(NTP_SRC)/.stage $(NTP_RULES) $(ICC) $(SDK)/62/.headers
	$(ICC) -nostdinc -DHAVE_CONFIG_H -I$(NTP_CFG) -I$(NTP_SRC)/include -I$(SYSROOT) \
	    -non_shared -mips2 -o32 -O2 -G 0 -c $(@:.o=.c) -o $@

$(D)/ntpdate.elf: $(NTP_OBJECTS)

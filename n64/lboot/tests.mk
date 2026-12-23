# Exercise the real parser, ELF scan and tuning logic in a disposable boot
# directory. These tests have no dependency on a previous IRIX build.
# Byte 39 is the low byte of big-endian ELF32 e_flags. Set EF_MIPS_ABI2
# (0x20) on a disposable copy to exercise o32 vs n32 detection.
.PHONY: test-sysgen compare-sysgen verify-sysgen
test-sysgen: $(MASTER)
	@set -e; $(stage_boot); \
	printf '%s\n' 'ngroups_max,64 = 30' 'ngroups_max,32 = 25' > "$$work/stune"; \
	$(call run_lboot,$(SYSTEM),"$$work/stune") > "$$work/log"; \
	grep -Eq '^int[[:space:]]+ngroups_max = [[:space:]]*0x19;' "$$work/boot/master.c"; \
	grep -q 'iprdstrategy' "$$work/boot/master.c"; grep -q 'ipcuinfo' "$$work/boot/master.c"; \
	grep -q 'ipjbread' "$$work/boot/master.c"; grep -q 'ipjbioctl' "$$work/boot/master.c"; \
	mv "$$work/boot/joy.o" "$$work/"; \
	if $(call run_lboot,$(SYSTEM),$(STUNE)) > "$$work/missing" 2>&1; then exit 1; fi; \
	grep -q 'INCLUDED subsystem joy' "$$work/missing"; mv "$$work/joy.o" "$$work/boot/"; \
	grep -q ' dnstubs.a ' "$$work/log"; mv "$$work/boot/dnstubs.a" "$$work/"; \
	$(call run_lboot,$(SYSTEM),$(STUNE)) > "$$work/log"; \
	if grep -q ' dnstubs.a ' "$$work/log"; then echo 'USE retained missing dnstubs.a'; exit 1; fi; \
	cp $(SYSTEM) "$$work/system"; printf '\nVECTOR: VME unsupported\n' >> "$$work/system"; \
	if $(call run_lboot,"$$work/system",$(STUNE)) > "$$work/log" 2>&1; then exit 1; fi; \
	grep -q 'does not support VECTOR' "$$work/log"; \
	cp "$$work/boot/kernel.o" "$$work/kernel.o"; \
	printf '\040' | dd of="$$work/boot/kernel.o" bs=1 seek=39 conv=notrunc 2>/dev/null; \
	if $(call run_lboot,$(SYSTEM),$(STUNE)) > "$$work/log" 2>&1; then exit 1; fi; \
	grep -q 'kernel.o: not an object file' "$$work/log"; \
	mv "$$work/kernel.o" "$$work/boot/"; \
	mv "$$work/boot/cartuart.o" "$$work/"; \
	if $(call run_lboot,$(SYSTEM),$(STUNE)) > "$$work/log" 2>&1; then exit 1; fi; \
	grep -q 'INCLUDED subsystem cartuart' "$$work/log"; \
	echo 'PASS lboot driver symbols, tagged stune, USE, VECTOR, n32 rejection and missing INCLUDE'

# Check the same two streams as compare-sysgen without a private IRIX file.
verify-sysgen: $(MASTER)
	@set -e; work=$$(mktemp -d $(MASTER_DIR)/verify.XXXXXX); trap 'rm -rf "$$work"' EXIT; \
	awk 'NF' $(MASTER) > "$$work/master.c"; cp $(MODULES) "$$work/modules"; \
	(cd "$$work" && shasum -a 256 -c "$(CURDIR)/n64/lboot/$(IDO_TARGET).sha256")

# Compare every nonblank line except native tool invocations. Compare the
# native ld input list separately, including repeated archives and order.
REFERENCE ?= out/native/$(if $(filter IP20,$(IDO_TARGET)),master.min.c,master.ip64.c)
compare-sysgen: $(MASTER)
	@test -s "$(REFERENCE)" || { echo 'Supply REFERENCE=... or fetch the IP64 reference with make native-master INDY=user@indy.' >&2; exit 1; }
	@set -e; work=$$(mktemp -d $(MASTER_DIR)/compare.XXXXXX); trap 'rm -rf "$$work"' EXIT; \
	awk 'NF && !/^\/\* (cc|ld) /' "$(REFERENCE)" > "$$work/indy"; \
	awk 'NF' $(MASTER) | cmp "$$work/indy" -; \
	awk '/^\/\* ld / { for (i=1; i<=NF; i++) if ($$i=="kernel.o") { \
	    printf "kernel.o master.o"; for (j=i+4; j<NF; j++) printf " %s", $$j; print "" } }' \
	    "$(REFERENCE)" | cmp $(MODULES) -; \
	echo 'PASS IRIX master.c tables and ordered module list'

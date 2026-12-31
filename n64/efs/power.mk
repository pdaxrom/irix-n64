# Build private copies of SGI's initpkg scripts for all bootable EFS images.
POWER_DIR := out/ip64-power
POWER_CMDS := halt reboot shutdown
POWER_SCRIPTS := $(addprefix $(POWER_DIR)/,$(POWER_CMDS) bcheckrc)
POWER_STAGE := $(POWER_DIR)/.ready
POWER_SRC := orig/eoe/cmd/initpkg

# Mounting /proc records /etc/mtab from statvfs. Run it after bcheckrc
# has checked the root and completed (or declined) the writable remount.
POWER_INIT := n64/efs/inittab.power
MULTI_INIT := $(POWER_INIT) n64/efs/multi/inittab.proc

$(POWER_STAGE): n64/efs/power.mk n64/efs/initpkg.patch n64/efs/bcheckrc $(addprefix $(POWER_SRC)/,$(addsuffix .sh,$(POWER_CMDS)))
	@set -eu; mkdir -p $(@D); \
	for p in $(POWER_CMDS); do install -m 700 $(POWER_SRC)/$$p.sh $(@D)/$$p; done
	git apply --directory=$(@D) --whitespace=error n64/efs/initpkg.patch
	install -m 700 n64/efs/bcheckrc $(@D)/bcheckrc
	touch $@

#!/bin/sh
set -eu
"${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf-nm" -n "$1" |
awk '$3 ~ /^(panic|cmn_err|cmn_err_tag|assfail|main|mlsetup|ip63_checkpoint|ip63_sd_init|vfs_mountroot|ip63_mount_var|ip63_progress|icode|execve|exece|ip63_root_report|ip63_devices_register|initmasterpda|tlbinfo_init|bioerror|sigtouthread|sigreturn|post_sig|sd_init|debug|printputbuf)$/ { print $1,$3 }' >"${2:-out/ip63/trace.txt}"
"${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf-nm" -D out/dev/irix65/bin/init |
awk '$3=="siglvl" {print $1,$3}' >>"${2:-out/ip63/trace.txt}"

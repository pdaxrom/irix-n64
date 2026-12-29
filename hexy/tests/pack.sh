#!/bin/sh
# Build portable inputs only. Run the extracted bundle on the Linux RTL host.
set -eu
base=out/ip63
mode=$1
image=root
direct=0
goal=IP63-SHELL-OK
limit=5000000000
case "$mode" in
    early) image=early; goal="IP63 EARLY PASS"; limit=400000000 ;;
    user|ebr) image=o32; direct=1; goal="IP63 SIGFPE PASS"; limit=400000000 ;;
    mmu) direct=1; goal="EFS root mounted read-only"; limit=300000000 ;;
    debug) direct=1 ;;
    signals) direct=1; goal=IP63-EOF-OK; limit=2800000000 ;;
    boot) goal=IP63-LOGIN-OK ;;
    shell) ;;
    long) limit=14000000000; goal=IP63-LONG-OK ;;
    *) echo "unsupported IP63 mode" >&2; exit 2 ;;
esac
dir=$(mktemp -d "$base/bundle.XXXXXX")
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/hexy/tests" "$dir/out/ip63"
cp hexy/tests/*.inc hexy/tests/commands hexy/tests/driver.sh hexy/tests/rtl.sh "$dir/hexy/tests/"
cp "$base/$image.efs" "$dir/root.efs"
if test "$direct" = 1; then
    cp "$base/direct.bin" "$dir/out/ip63/"
    elf=direct.elf
else
    elf=unix.ip63
fi
if test "$mode" != early; then
    sh hexy/tests/trace.sh "$base/out/$elf" "$dir/out/ip63/trace.txt"
fi
if test "$mode" = signals; then cp hexy/tests/signals "$dir/hexy/tests/commands"; fi
if test "$mode" = long; then
    printf 'sleep 92\nuname -m\necho IP63-"LONG"-OK\n' >>"$dir/hexy/tests/commands"
fi
printf '#!/bin/bash\nset -eu\ncd "$(dirname "$0")"\nDIRECT=%s bash hexy/tests/rtl.sh %s "%s"\n' \
    "$direct" "$limit" "$goal" >"$dir/run.sh"
export COPYFILE_DISABLE=1
if test "$mode" = ebr; then
    sed 's/^DIRECT=/IP63_EBR=1 DIRECT=/' "$dir/run.sh" >"$dir/ebr.sh"
    mv "$dir/ebr.sh" "$dir/run.sh"
fi
tar --format=ustar -C "$dir" -czf "$base/$mode.tgz" run.sh hexy out root.efs
echo "Verilator inputs: $base/$mode.tgz"

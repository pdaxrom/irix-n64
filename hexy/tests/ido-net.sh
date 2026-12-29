#!/bin/bash
# Use a separate directory and the tested DIRECT model from net-rtl.sh.
set -euo pipefail
src=${NET_DIR:-out/ip63/te0/dma-e100}
case ${IDO_MIX:-0} in
    0) guest=hxidoload; testname=dma; suffix=ido ;;
    1) guest=hxidomix; testname=ring; suffix=ido-mix ;;
    *) exit 2 ;;
esac
dir=${IDO_DIR:-out/ip63/te0/dma-$suffix}
make -f hexy/ido/user.mk "out/ip63/bin/$guest"
mkdir "$dir"
mkdir -p "$dir/out/ip63"
cp "$src"/monitor*.hex "$src"/driver "$dir/"
cp "$src"/out/ip63/{direct.bin,trace.txt} "$dir/out/ip63/"
python3 hexy/tests/ido-card.py "${MULTI_EFS:-out/ip63/te0/multi/root.efs}" "out/ip63/bin/$guest" "$dir/card.img"
verify=$PWD/hexy/tests/$testname-verify.py
cd "$dir"
export LOCAL=1 IP63_PRELOAD=$PWD/out/ip63/direct.bin PMAX_DELAY_WRITES=1
./driver - "$PWD/card.img" 7500000000 'HX CHECK PASS' --rom >rtl.log 2>events.log
grep -F "HX IDO PASS" uart.log
python3 "$verify"

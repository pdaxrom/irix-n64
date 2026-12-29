#!/bin/bash
# Direct O32 diagnostic kernel and a private SD file. No physical interfaces.
set -euo pipefail
export PATH=/opt/homebrew/opt/gnu-sed/libexec/gnubin:/opt/homebrew/opt/make/libexec/gnubin:$PATH
export PMAX=$(cd "${PMAX:-../pmax}" && pwd)
export VERILATOR_INCLUDE="$(verilator -getenv VERILATOR_ROOT)/include"
export HX_NET_TEST=1 IP63_LARGE_IMAGE=1 DIRECT=1 LOCAL=1
unset KEYBOARD NO_MOUSE IP63_EBR IP63_COMMANDS PMAX_BIOS_KEYS
root=$PWD
[[ ${1:-test} =~ ^[A-Za-z0-9_-]+$ ]]
export MODEL="${MODEL:-$root/out/ip63/te0/model-ring}"
dir="$root/out/ip63/te0/${1:-test}"
mkdir -p "$MODEL" "$dir/out/ip63"
make -j8 ip63-io-debug >"$dir/kernel.log" 2>&1
guest=hxtecheck
if [[ ${RING_STRESS:-0} == 1 ]]; then guest=hxringcheck; fi
make -f hexy/ido/user.mk out/ip63/bin/"$guest" >"$dir/user.log" 2>&1
sed "s|out/ip63/bin/hxcheck|out/ip63/bin/$guest|" out/ip63/io.proto >"$dir/test.proto"
SOURCE_DATE_EPOCH=946684800 out/macos-efs/mkfs_efs -q "$dir/root.new" 32768 512 1 32 511 1 1 "$dir/test.proto"
mv "$dir/root.new" "$dir/root.efs"
cp out/ip63/direct.bin "$dir/out/ip63/"
sh hexy/tests/trace.sh out/ip63/out/direct.elf "$dir/out/ip63/trace.txt"
python3 - "$dir" <<'PY'
import pathlib, sys, struct
d = pathlib.Path(sys.argv[1])
with (d/'card.img').open('wb') as f:
    f.seek(462)
    f.write(struct.pack('<4xB3xII', 0x83, 65536, 32768))
    f.seek(510)
    f.write(b'\x55\xaa')
    f.seek(65536*512)
    f.write((d/'root.efs').read_bytes())
PY
if [[ ! -f $MODEL/obj/Vtang_dock_sim__ALL.a || hexy/tests/extra.v -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/boards/tang-primer-20k-dock/tang_ethernet.v" -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/boards/tang-primer-20k-dock/tang_rmii.v" -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/rtl/myfpga_bram_soc.v" -nt $MODEL/tang_dock_sim.v ||
      hexy/tests/ports.v -nt $MODEL/tang_dock_sim.v || hexy/tests/model.sh -nt $MODEL/tang_dock_sim.v ]]; then
    (cd "$MODEL" && bash "$root/hexy/tests/model.sh" >model.log 2>&1)
fi
cd "$dir"
test -L hexy || ln -s "$root/hexy" hexy
source hexy/tests/full-driver.sh
./driver - "$dir/card.img" 1350000000 'HX CHECK PASS' --rom >rtl.log 2>events.log || {
    tail -n 20 uart.log events.log
    exit 1
}
cat uart.log
grep -E 'PASS Tang RTL .*writes=0' rtl.log
if [[ $guest == hxringcheck ]]; then
    python3 hexy/tests/ring-verify.py
    exit
fi
grep -F 'HX PACE filtered 16 full 0' uart.log
grep -F 'HX PACE UDP 16 PASS' uart.log
grep -F 'HX POLL received 1 irq 0' uart.log
awk '/HX TX counts/ {ok=$4>0 && $4==$5} END {exit !ok}' uart.log
grep -F 'HX PHY RECOVERY PASS' uart.log
grep -F 'HX RX ORDER PASS' uart.log
grep -F 'HX ERRORS PASS' uart.log
speed=100
if [[ -n ${SLOW:-} ]]; then speed=10; fi
python3 hexy/tests/net-verify.py . "${EXPECT_MAC:-ring}" "$speed"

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
kernel=out/ip63/direct.bin
symbols=out/ip63/out/direct.elf
limit=1450000000
case ${TE_VARIANT:-8} in
    8) ;;
    stream) guest=hxstream; limit=3800000000 ;;
    rate) guest=hxrate; limit=3800000000 ;;
    soak) guest=hxsoak; limit=5000000000 ;;
    bursts) guest=hxbursts; limit=5000000000 ;;
    4|16|pio|alloc)
        symbols=out/ip63/out/te-$TE_VARIANT.elf
        make -f n64/ido/Makefile IDO_TARGET=IP63 "$symbols" >>"$dir/kernel.log" 2>&1
        kernel=out/ip63/te-$TE_VARIANT.bin
        if [[ $TE_VARIANT == alloc ]]; then guest=hxalloc; fi
        ;;
    *) exit 2;;
esac
if [[ ${PIO_STREAM:-0} == 1 && ${TE_VARIANT:-} == pio ]]; then guest=hxstream; limit=3800000000; fi
if [[ ${PIO_STREAM:-0} == rate && ${TE_VARIANT:-} == pio ]]; then guest=hxrate; limit=3800000000; fi
if [[ ${DMA_STRESS:-0} == 1 ]]; then guest=hxdmacheck; limit=7200000000; fi
if [[ ${RING_STRESS:-0} == 1 ]]; then guest=hxringcheck; fi
if [[ ${HX_SERVICES:-0} == 1 ]]; then guest=hxservices; limit=5200000000; fi
make -f hexy/ido/user.mk out/ip63/bin/"$guest" >"$dir/user.log" 2>&1
sed "s|out/ip63/bin/hxcheck|out/ip63/bin/$guest|" out/ip63/io.proto >"$dir/test.proto"
if [[ $guest == hxservices ]]; then
    for util in proclaim route; do
        out/macos-efs/efscat "${MULTI_EFS:-out/ip63/te0/multi/root.efs}" /usr/etc/"$util" >"$dir/$util"
    done
    sed -i -e '/^    etc d/a\        netstart ---755 0 0 n64/efs/netstart' \
        -e '/^    usr d/a\        etc l--777 0 0 ../sbin' \
        -e "/^    sbin d/a\\        proclaim ---755 0 0 $dir/proclaim\\n        route ---755 0 0 $dir/route" "$dir/test.proto"
fi
SOURCE_DATE_EPOCH=946684800 out/macos-efs/mkfs_efs -q "$dir/root.new" 32768 512 1 32 511 1 1 "$dir/test.proto"
mv "$dir/root.new" "$dir/root.efs"
cp "$kernel" "$dir/out/ip63/direct.bin"
sh hexy/tests/trace.sh "$symbols" "$dir/out/ip63/trace.txt"
if [[ ${HX_RX_LATENCY:-0} == 1 ]]; then
    # Match RMII and stack entries by ordinal only on the lossless profile.
    [[ $guest == hxrate && ${HX_RX_PROBE:-0} == 1 && ${HX_RX_BANKS:-2} == 2 ]]
    "${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf-nm" -n "$symbols" |
        awk '$3=="ether_input" { print $1,$3; n++ } END {exit n!=1}' >> "$dir/out/ip63/trace.txt"
fi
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
config="${HX_RX_BANKS:-2} ${HX_BIG_ENDIAN:-2} ${ACCEL:-1} ${HX_RX_PROBE:-0} $PMAX"
if [[ ! -f $MODEL/obj/Vtang_dock_sim__ALL.a || $(cat "$MODEL/config" 2>/dev/null || :) != "$config" ||
      hexy/tests/extra.v -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/boards/tang-primer-20k-dock/tang_ethernet.v" -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/boards/tang-primer-20k-dock/tang_ddr_bridge.v" -nt "$MODEL/tang_dock_sim.v" ||
      "$PMAX/rtl/myfpga_sdram_soc.v" -nt "$MODEL/tang_dock_sim.v" ||
      hexy/tests/rx-monitor.v -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/rtl/mips2_pipeline.v" -nt "$MODEL/tang_dock_sim.v" ||
      "$PMAX/tests/tang_dock_sim.v" -nt "$MODEL/tang_dock_sim.v" ||
      hexy/tests/rx-bridge.v -nt "$MODEL/tang_dock_sim.v" ||
      hexy/tests/connect.v -nt "$MODEL/tang_dock_sim.v" ||
      "$PMAX/boards/tang-primer-20k-dock/tang_rmii.v" -nt $MODEL/tang_dock_sim.v ||
      "$PMAX/rtl/myfpga_bram_soc.v" -nt $MODEL/tang_dock_sim.v ||
      hexy/tests/ports.v -nt $MODEL/tang_dock_sim.v || hexy/tests/model.sh -nt $MODEL/tang_dock_sim.v ]]; then
    (cd "$MODEL" && bash "$root/hexy/tests/model.sh" >model.log 2>&1 && echo "$config" >config)
fi
cd "$dir"
test -L hexy || ln -s "$root/hexy" hexy
source hexy/tests/full-driver.sh
./driver - "$dir/card.img" "$limit" 'HX CHECK PASS' --rom >rtl.log 2>events.log || {
    tail -n 20 uart.log events.log
    exit 1
}
cat uart.log
grep -E 'PASS Tang RTL .*writes=0' rtl.log
if [[ $guest == hxstream || $guest == hxrate ]]; then
    if [[ ${TE_VARIANT:-} == pio ]]; then
        grep -F 'HX PIO irqmax=' uart.log
        grep -F 'RX_BL8=0 ' events.log
    else
        grep -F 'HX DDR ' uart.log
    fi
    grep -F 'HX STREAM PASS' uart.log
    python3 hexy/tests/stream-verify.py
    exit
fi
if [[ $guest == hxalloc ]]; then
    grep -F 'HX ALLOC AND RATE PASS' uart.log
    grep -F 'cancel=1 faults=0' uart.log
    exit
fi
if [[ $guest == hxservices ]]; then
    test "$(grep -c '^Integral Ethernet: te0,' uart.log)" = 1
    grep -F 'DHCPACK 192.0.2.2' uart.log
    grep -F 'HX TCP PASS' uart.log
    awk '/^TCP echo / {n+=$3} END {exit n!=1024}' rmii.log
    test "$(grep -c 'ECM DHCP OFFER' events.log)" = 1
    grep -q 'ECM DHCP ACK' events.log
    grep -q '1 packets received' uart.log
    if grep -q 'ALERT: arp:' uart.log; then exit 1; fi
    grep -E 'PASS Tang RTL .*writes=0' rtl.log
    exit
fi
if [[ $guest == hxdmacheck || $guest == hxbursts || $guest == hxsoak ]]; then
    python3 hexy/tests/dma-verify.py
    exit
fi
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

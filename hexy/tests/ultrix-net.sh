#!/bin/bash
# Dedicated Verilator run. No host network, disk or serial device.
set -eu
src=$(cd "$(dirname "$0")" && pwd)
obj=${MODEL:?}/obj
V=$(verilator -getenv VERILATOR_ROOT)/include
: "${HX_KERNEL:?}" "${CROSS:?}" "${PMAX:?}"
test "$("${CROSS}readelf" -h "$HX_KERNEL" |awk '/Entry point address/{print $4}')" = 0x80030000
"${CROSS}objcopy" -O binary "$HX_KERNEL" root.bin
sed -e '/^int main(/i #include "devices.hpp"\nstatic double sim_cycles; double sc_time_stamp() {return sim_cycles;}' \
    -e '/^        dut.clk=0;$/a\        sim_cycles=cycles; hw.phy.step(dut);' \
    -e '/^        dut.clk=1;dut.eval();/i\        hw.phy.step(dut);' \
    -e "/^    Uart uart;/r $src/ultrix-load.inc" \
    -e "/console.push_back(char(byte))/r $src/ultrix-console.inc" \
    -e '/dut.sd_miso=card.tick/a\        hw.phy.mdio(dut); if (dropUntil && cycles>=dropUntil) {dropUntil=0; hw.phy.link=true;}' \
    -e '/memory.capture(dut);/a\            if(dut.rx_dma_req) throw std::runtime_error("unexpected RX DMA");' \
    -e 's/card.allow_write=bios_keys || connected || test_multiuser || test_x11 || test_toolchain;/card.allow_write=false;/' \
    -e '/PASS Tang RTL/i\    if (!hw.phy.arp || !hw.phy.icmp || hw.phy.udp!=16 || step!=5) throw std::runtime_error("incomplete network test");' \
    "$PMAX/tests/tang_dock_sim.cpp" >driver.cpp
g++ -O3 -march=native -DHX_DOCK -DHX_NET_TEST -std=c++17 -I"$src" -I"$V" -I"$V/vltstd" -I"$obj" -I"$PMAX/tests" -I"$PMAX/firmware/tang-boot" driver.cpp "$obj"/verilated*.o "$obj"/Vtang_dock_sim__ALL.a -pthread -o driver
# Pass the standard bootinfo and use the kernel's default md0 root.
printf '%s\n' 3c1d8002 27bdfbe0 3c04504d 34844158 3c05a002 24a5fc00 00003021 00003821 3c1fbfc0 3c198003 03200008 00000000 >monitor.hex
for ((i=12;i<2560;i++)); do echo 00000000; done >>monitor.hex
head -2048 monitor.hex >monitor-low.hex
sed -n '2049,2560p' monitor.hex >monitor-high.hex
LOCAL=1 ./driver - - 1700000000 'ULTRIX NETWORK VERIFIED' --rom >rtl.log 2>events.log
grep -E 'te0:|ULTRIX UDP|packets received|PASS Tang RTL' rtl.log

#!/bin/bash
# Extend the upstream simulation driver, linking the actual Verilated SoC.
# "direct" loads only the kernel and argument fixture for shorter debug runs.
# The normal mode keeps the firmware ROM, BIOS and DDR model unchanged.
set -eu
obj=$sim/sim/obj
v=$HOME/Work/FPGA/toolchains/tang-sim/usr/share/verilator/include
src=$PMAX/tests/tang_dock_sim.cpp
if [[ ! -x driver || $src -nt driver || $obj/Vtang_dock_sim__ALL.a -nt driver ||
      hexy/tests/driver.sh -nt driver || hexy/tests/load.inc -nt driver ||
      hexy/tests/console.inc -nt driver || hexy/tests/watch.inc -nt driver ||
      hexy/tests/trace.inc -nt driver ]]; then
echo '#include "Vtang_dock_sim___024root.h"' > driver.cpp
sed -e '/^    Uart uart;/r hexy/tests/load.inc' \
    -e '/if(profile)cpu_profile.sample/r hexy/tests/trace.inc' \
    -e '/dut.sd_miso=card.tick/r hexy/tests/watch.inc' \
    -e '/console.push_back(char(byte))/r hexy/tests/console.inc' \
    -e 's/card.allow_write=bios_keys || connected || test_multiuser || test_x11 || test_toolchain;/card.allow_write=false;/' \
    "$src" >> driver.cpp
grep -Fq "card.allow_write=false;" driver.cpp
grep -Fq "transcript.put" driver.cpp
g++ -O3 -std=c++17 -I"$v" -I"$v/vltstd" -I"$obj" -I"$PMAX/tests" -I"$PMAX/firmware/tang-boot" \
    driver.cpp "$obj"/verilated*.o "$obj"/Vtang_dock_sim__ALL.a -pthread -o driver
fi
if [[ ${DIRECT:-0} == 1 ]]; then
    export IP63_PRELOAD="$PWD/out/ip63/direct.bin"
    # Reset stub passes a0=1 a1=0x8001fd00 a2=0x8001fd10 a3=0.
    if [[ -n ${IP63_EBR:-} ]]; then
        # Put Count near rollover before entering the kernel. It crosses
        # zero while the timer is live, before mountroot and fork.
        printf '%s\n' 3c08feb0 40884800 00000000 00000000 >monitor.hex
        words=12
    else
        : >monitor.hex
        words=8
    fi
    printf '%s\n' 24040001 3c058002 24a5fd00 24a60010 00003821 3c088002 01000008 00000000 >>monitor.hex
    for ((i=words;i<2560;i++)); do echo 00000000; done >>monitor.hex
else
    unset IP63_PRELOAD
    cp "$sim/firmware/monitor.hex" .
fi

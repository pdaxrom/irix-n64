#!/bin/bash
# Run inside a private directory with the enriched Verilator model.
set -eu
obj=${MODEL:?}/obj
if [[ ${HX_SERVICES:-0} == 1 ]]; then
    sed -n '/^  void answerDHCP()/,/^  }$/ {
        /std::fprintf(stderr, "ECM DHCP tx=/,+1d
        /telnet.phase/d
        p
    }' hexy/../n64/ares/ecm.hpp >dhcp.inc
    grep -q '++dhcp' dhcp.inc
fi
v=${VERILATOR_INCLUDE:-"$HOME/Work/FPGA/toolchains/tang-sim/usr/share/verilator/include"}
src=$PMAX/tests/tang_dock_sim.cpp
echo '#include "Vtang_dock_sim___024root.h"' > driver.cpp
if [[ ${HX_RX_LATENCY:-0} == 1 ]]; then
    echo '#define HX_RX_LATENCY 1' >> driver.cpp
fi
sed -e '/^int main(/i #include "devices.hpp"' \
    -e '/^        dut.clk=0;$/a\        hw.phy.step(dut);' \
    -e '/^        dut.clk=1;dut.eval();/i\        hw.phy.step(dut);' \
    -e '/^    Uart uart;/r hexy/tests/load.inc' \
    -e '/^    Uart uart;/a\    Devices hw; hw.init(dut);' \
    -e '/if(profile)cpu_profile.sample/r hexy/tests/trace.inc' \
    -e '/memory.capture(dut);/a\            hw.rx_dma(dut);' \
    -e '/dut.sd_miso=card.tick/r hexy/tests/watch.inc' \
    -e '/dut.sd_miso=card.tick/a\        hw.tick(dut,cycles,uart);' \
    -e '/console.push_back(char(byte))/r hexy/tests/console.inc' \
    -e 's/uart.input.insert(uart.input.end(),bios_keys/if(hw.keyboard)hw.key.type(98); else uart.input.insert(uart.input.end(),bios_keys/' \
    -e 's/card.allow_write=bios_keys || connected || test_multiuser || test_x11 || test_toolchain;/card.allow_write=false;/' \
    -e '/PASS Tang RTL/i\    hw.report(memory.bytes);' "$src" >> driver.cpp
grep -q 'card.allow_write=false;' driver.cpp
if [[ ${IP63_LARGE_IMAGE:-0} == 1 ]]; then
    # Preserve the PMAX SPI model. Use a read-only file for its sectors
    # so that sparse multi-GiB EBR fixtures don't require a huge vector.
    sed -e 's/std::vector<uint8_t> disk;/std::vector<uint8_t> disk; std::ifstream media;/' \
        -e '/if(uint64_t(lba)\*512<disk.size())/,+2c\
                media.seekg(uint64_t(lba)*512);\
                if(!media.read((char*)data.data(),512)) throw std::runtime_error("short SD read");' \
        "$PMAX/tests/sd_card_model.hpp" >sd_card_file.hpp
    sed -i -e 's/"sd_card_model.hpp"/"sd_card_file.hpp"/' \
        -e '/std::ifstream image(argv\[2\]/,/const auto sectors=uint64_t(card.disk.size()/c\
        card.media.open(argv[2],std::ios::binary | std::ios::ate);\
        if (!card.media || card.media.tellg()<=0 || card.media.tellg()%512) throw std::runtime_error("SD image");\
        const auto sectors=uint64_t(card.media.tellg())/512;' driver.cpp
    grep -q 'media.seekg' sd_card_file.hpp
    grep -q 'card.media.open' driver.cpp
    if [[ $(uname -s) == Darwin ]]; then
        sed -i '/^int main(/i static double sim_cycles; double sc_time_stamp() { return sim_cycles; }
            /if(cycles==16)dut.reset=0;/i\        sim_cycles=double(cycles);
        ' driver.cpp
    fi
fi
g++ -O3 -march=native -DHX_DOCK ${HX_NET_TEST:+-DHX_NET_TEST} ${HX_SERVICES:+-DHX_SERVICES -I.} -std=c++17 -Ihexy/tests -I"$v" -I"$v/vltstd" -I"$obj" -I"$PMAX/tests" -I"$PMAX/firmware/tang-boot" \
    driver.cpp "$obj"/verilated*.o "$obj"/Vtang_dock_sim__ALL.a -pthread -o driver
source <(sed -n '/^if \[\[ .*DIRECT/,$p' hexy/tests/driver.sh)
head -2048 monitor.hex > monitor-low.hex
sed -n '2049,2560p' monitor.hex >monitor-high.hex
test "$(wc -l < monitor-high.hex)" -eq 512
! tail -n +2561 monitor.hex | grep -v '^00000000$'

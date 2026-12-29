#!/bin/bash
# Build a private simulation wrapper, using the same IP blocks as the Dock.
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
board=$PMAX/boards/tang-primer-20k-dock
accel=${ACCEL:-1}
[[ $accel == 1 || $accel == 0 ]]
sed -e "/input wire clk,ddr_clk/r $src/ports.v" \
    -e "/wire warm_reset_request/r $src/extra.v" \
    -e 's/\.VGA_ENABLE(1)/.VGA_ENABLE(1),.TANG_BANKED_ROM(1),.ETHERNET_ENABLE(1)/' \
    -e "s/\.GRAPHICS_ACCEL(1)/.GRAPHICS_ACCEL($accel)/" \
    -e "/\.ps2_clock_in/r $src/connect.v" -e '/\.ps2_clock_in/d' \
    "$PMAX/tests/tang_dock_sim.v" > tang_dock_sim.v
grep -q 'ETHERNET_ENABLE(1)' tang_dock_sim.v
dma=()
if grep -q 'module tang_rx_dma ' "$board/tang_ethernet.v"; then
    banks=${HX_RX_BANKS:-2}
    [[ $banks == 1 || $banks == 2 || $banks == -1 || $banks == 0 ]]
    dma=(-DHX_RX_DMA="$banks")
    if [[ ${HX_RX_PROBE:-0} == 1 && $banks == 2 ]]; then
        sed -i "/^    wire warm_reset_request/r $src/rx-monitor.v" tang_dock_sim.v
    fi
    enabled=1
    if [[ $banks == 0 ]]; then enabled=0; fi
    sed -i -e "s/\\.BLITTER(1)/.BLITTER(1),.RX_DMA($enabled)/" \
        -e "s/\\.ETHERNET_ENABLE(1)/.ETHERNET_ENABLE(1),.RX_DMA($enabled)/" \
        -e "/\.blit_valid(blit_valid)/r $src/rx-bridge.v" tang_dock_sim.v
fi
cpu=(-GMIPS2=1 -GR4K=1 -GBIG_ENDIAN="${HX_BIG_ENDIAN:-1}" -GHW_FPU=1)
if [[ ${HX_ULTRIX:-0} == 1 ]]; then
    cpu=(-GMIPS2=0 -GR4K=0 -GBIG_ENDIAN=0 -GHW_FPU=1)
fi
verilator --cc -O3 --top-module tang_dock_sim --Mdir obj ${HX_NET_TEST:+-DHX_NET_TEST} \
    "${cpu[@]}" "${dma[@]}" -Wno-PINMISSING -Wno-WIDTH \
    "$PMAX"/rtl/*.v "$board"/tang_{clocks,ddr_bridge,blitter,ethernet,mdio,rmii,pt8211}.v tang_dock_sim.v
make -C obj -f Vtang_dock_sim.mk -j6 OPT_FAST="-O3 -march=native" Vtang_dock_sim__ALL.a verilated.o verilated_threads.o

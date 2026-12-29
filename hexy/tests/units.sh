#!/bin/bash
# Run PMAX's stand-alone benches with Verilator in this private directory.
set -eu
ulimit -c 0
board=${PMAX:?}/boards/tang-primer-20k-dock
rtl=$PMAX/rtl
fail=0
run_bench() {
    local top=tb_$1
    shift
    mkdir -p "$top"
    local src="$PMAX/tests/$top.v"
    # With COMPARE=0 these scopes do not elaborate. Verilator resolves
    # their force/release references even without the historical netlists.
    if [[ $top == tb_audio || $top == tb_ps2_mmio ]]; then
        grep -q 'parameter .*COMPARE=0' "$src"
        sed '/^ generate if(COMPARE/,/^ end endgenerate/d' "$src" >"$top/fixture.v"
        src=$top/fixture.v
    fi
    if verilator --binary -j 2 --timing -Wno-fatal --Mdir "$top" --top-module "$top" \
        "$@" "$src" >"$top/build.log" 2>&1 &&
       timeout 120 ./"$top/V$top" >"$top/test.log" 2>&1 &&
       grep -F 'PASS' "$top/test.log"; then
        return
    fi
    echo "Failed $top" >&2
    tail -n 3 "$top/build.log" "$top/test.log" 2>/dev/null || true
    fail=1
}
verilator --version
run_bench cache_bl8 "$rtl/mips1_cache_bl8.v"
run_bench vga -GTANG=1 "$rtl/myfpga_vga.v" "$rtl/myfpga_dma_pair.v" "$board/tang_ddr_bridge.v"
run_bench tang_graphics "$board"/tang_{blitter,ddr_bridge}.v "$rtl/myfpga_vga.v"
run_bench audio -GTANG=1 "$rtl/myfpga_audio.v"
run_bench tang_ethernet "$board"/tang_{ethernet,mdio,rmii}.v
# Preserve the internal wires forced by the FIFO arrival race tests.
run_bench ps2_mmio --public-flat-rw "$rtl"/{u386_us_clock,u386_ps2_port,myfpga_ps2}.v "$PMAX/tests/ps2_device_model.v"
run_bench ps2_port -GCLOCK_HZ=96000000 -GSTRIDE=31 "$rtl"/{u386_us_clock,u386_ps2_port}.v
exit "$fail"

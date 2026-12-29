#!/bin/bash
# A short keyboard test using the release2 Verilator build, no physical I/O.
set -euo pipefail
tc=${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf
p=${PMAX:-../pmax}
o=out/ip63/tang11/kbd-rtl
mkdir -p "$o"
for src in hexy/tests/kbd-rtl.c "$p/bios/ps2_keyboard.c" "$p/bios/myfpga_input_decode.c"; do
    "$tc-gcc" -EB -march=mips2 -mabi=32 -msoft-float -mno-abicalls -fno-pic -G0 \
        -ffreestanding -fno-builtin -fno-stack-protector -O2 -Wall -Wextra -Werror \
        -ffunction-sections -fdata-sections -std=gnu99 -I"$p/firmware/tang-boot" -I"$p/bios" \
        -c "$src" -o "$o/$(basename "$src" .c).o"
done
"$tc-as" -EB -mips2 -msoft-float -32 -o "$o/start.o" "$p/firmware/sd_install_uart_start.S"
"$tc-ld" -EB -m elf32ebmip --gc-sections --defsym=smoke_address=0x80020000 \
    -T "$p/tests/sdboot_uart_payload.ld" -o "$o/kbd.elf" "$o/start.o" \
    "$o/kbd-rtl.o" "$o/ps2_keyboard.o" "$o/myfpga_input_decode.o"
"$tc-objcopy" -O binary "$o/kbd.elf" "$o/kbd.bin"
# Relink the updated external keyboard fixture, keeping release2 untouched.
sim=out/ip63/tang11/release2/sim
v=${VERILATOR_INCLUDE:-$(verilator -getenv VERILATOR_ROOT)/include}
"${CXX:-g++}" -O3 -march=native -DHX_DOCK -std=c++17 -Ihexy/tests -I"$v" \
    -I"$v/vltstd" -I"$sim/obj" -I"$p/tests" -I"$p/firmware/tang-boot" \
    "$sim/driver.cpp" "$sim"/obj/verilated*.o "$sim/obj/Vtang_dock_sim__ALL.a" -pthread -o "$o/driver"
cd "$o"
python3 - <<'PY'
from pathlib import Path
m = ['3c088002','01000008','00000000'] + ['00000000'] * (2560 - 3)
for name,part in [('monitor',m),('monitor-low',m[:2048]),('monitor-high',m[2048:])]:
    Path(name+'.hex').write_text(''.join(x+'\n' for x in part))
PY
unset IP63_COMMANDS KEYBOARD SLOW NO_MOUSE PMAX_BIOS_KEYS IP63_EBR
LOCAL=1 IP63_PRELOAD="$PWD/kbd.bin" ./driver - \
    "$PWD/../release2/sim/sd-test.img" 60000000 'IP63 PS2 END' --rom >rtl.log 2>events.log
cat uart.log
echo
grep -q 'IP63 PS2 PASS' uart.log
grep 'PASS Tang RTL .*writes=0' rtl.log
test "$(sed -n 's/^\[PS2 1 host \([0-9a-f]*\)\]$/\1/p' events.log | paste -sd ' ' -)" = 'f5 f5 f0 2 f4'

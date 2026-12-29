#!/bin/bash
# Run in a private Verilator workspace with the unified LE/BE model.
# Usage: PMAX=/path/to/pmax bash hexy/tests/power.sh /path/to/dual card.img
set -euo pipefail
sim=$(cd "${1:?dual model directory}" && pwd)
card=$(realpath "${2:?test card image}")
test -f "$card"
cross=${CPU_CROSS:-mips64-elf-}
kernel=$PWD/out/ip63/out/unix.ip63
gp=$("${cross}nm" "$kernel" | awk '$3=="_gp" {print "0x"$1}')
test -n "$gp"
DIRECT=1 HX_BIG_ENDIAN=2
source hexy/tests/driver.sh
mkdir -p power
export IP63_PRELOAD=$PWD/power/unix.bin
"${cross}objcopy" -O binary "$kernel" "$IP63_PRELOAD"
for action in halt reboot; do
    dir=power/$action
    mkdir -p "$dir"
    if [[ $action = reboot ]]; then
        func=1
        want=LE-ROM
        printf 'IP63 restarting through ROM\nLE-ROM' >"$dir/expected"
    else
        func=0
        want='IP63 halted. Press Reset to restart.'
        printf '%s' "$want" >"$dir/expected"
    fi
    "${cross}gcc" -c -EB -mips2 -mabi=32 -G0 -mno-abicalls -fno-pic \
        -DKERNEL_GP="$gp" -DBOOT_FUNC="$func" hexy/tests/power.S -o "$dir/rom.o"
    (
        cd "$dir"
        "${cross}ld" -EB -m elf32ebmip -G0 --just-symbols="$kernel" \
            -Ttext 0xbfc00000 -e _start rom.o -o rom.elf
        "${cross}objcopy" -O binary -j .text rom.elf rom.bin
        od -An -v -tx1 rom.bin | tr -d ' \n' | fold -w8 |
            awk '{print} END {for(i=NR;i<2560;i++) print "00000000"}' >monitor.hex
        ../../driver - "$card" 17000000 "$want" --rom >rtl.log 2>events.log
        tr -d '\r' <uart.log | sed '/^$/d' >actual
        test "$(cat actual)" = "$(cat expected)"
        if grep -Fq '[trap ' events.log; then exit 1; fi
        grep -E 'PASS Tang RTL .*SD reads=0 writes=0$' rtl.log
        echo "IP63 mdboot $action PASS"
    )
done

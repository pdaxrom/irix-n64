#!/bin/bash
set -eu
tc=${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf
p=${PMAX:-../pmax}
o=out/ip63/tang11
mkdir -p "$o"
cc -O2 ../ultrix/bios/tools/gen-crc32.c -o "$o/gen-crc"
"$o/gen-crc" >"$o/crc32_table.h"
"$tc-as" -EB -mips2 -msoft-float -32 -o "$o/start.o" "$p/firmware/sd_install_uart_start.S"
for mode in fat full; do
    opt=
    if test "$mode" = full; then opt=-DFULL_ROOT; fi
    "$tc-gcc" -EB -march=mips2 -mabi=32 -msoft-float -mno-abicalls -fno-pic -G0 \
        -ffreestanding -fno-builtin -fno-stack-protector -O2 -Wall -Wextra -Werror \
        -ffunction-sections -fdata-sections -std=gnu99 -I"$p/firmware/tang-boot" -I"$p/bios" \
        -I"$o" $opt -c hexy/tang/card-scan.c -o "$o/$mode.o"
    "$tc-ld" -EB -m elf32ebmip --gc-sections -T "$p/tests/sdboot_uart_payload.ld" \
        -o "$o/$mode.elf" "$o/start.o" "$o/$mode.o"
    if "$tc-nm" "$o/$mode.elf" | grep sd_write; then exit 1; fi
done

#!/bin/bash
set -eu
tc=${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf
p=${PMAX:-../pmax}
o=out/ip63/tang11
mkdir -p "$o"
for name in sdprobe sd-late; do
    "$tc-gcc" -EB -march=mips2 -mabi=32 -msoft-float -mno-abicalls -fno-pic -G0 \
        -ffreestanding -fno-builtin -fno-stack-protector -O2 -Wall -Wextra -Werror \
        -ffunction-sections -fdata-sections -std=gnu99 -I"$p/firmware/tang-boot" -I"$p/bios" \
        -c hexy/tang/$name.c -o "$o/$name.o"
    "$tc-as" -EB -mips2 -msoft-float -32 -o "$o/start.o" "$p/firmware/sd_install_uart_start.S"
    "$tc-ld" -EB -m elf32ebmip --gc-sections -T "$p/tests/sdboot_uart_payload.ld" -o "$o/$name.elf" "$o/start.o" "$o/$name.o"
    if "$tc-nm" "$o/$name.elf" | grep sd_write; then exit 1; fi
    "$tc-nm" "$o/$name.elf" | grep 'sd_read\|read_once\|sd_initialize\|_start$'
done

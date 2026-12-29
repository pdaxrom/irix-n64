"""Build the PMAX HG installer for BE in a private tree. Does not access a device."""
import struct
import subprocess
import sys
import zlib
from pathlib import Path

pmax = Path("../pmax")
fw = pmax / "firmware"
bios = Path("../ultrix/bios")
host = pmax / "tools/uart-boot"
base = Path("out/ip63/sd-ido")
update = sys.argv[1:] == ["--published-p20"]
if sys.argv[1:] and not update:
    raise SystemExit("usage: build.py [--published-p20]")
out = Path("out/ip63/tang11/multi-sd") if update else base
cc = Path.home() / "Library/n64-toolchain/bin/mips64-elf-gcc"
meta = (base / "layout/mbr-0-1.bin").read_bytes()
if update:
    # The MBR was extended after the initial installation. Never relax the
    # original installer's identity check to accept an arbitrary card.
    def record(lba):
        name = f"after-{lba}.bin"
        data = (base / "published" / name).read_bytes()
        if len(data) != 512 or data != (out / "before" / name).read_bytes():
            raise ValueError(f"card mismatch at {lba}")
        return data
    meta = record(0) + record(1)
if len(meta) != 1024 or meta[510:518] != b"\x55\xaaUJ11SD":
    raise ValueError("expected the MBR and UJ11SD metadata backup")
capacity, = struct.unpack_from("<I", meta, 512 + 24)
start = 4194304
root = start + 2048
swap = root + 2097152 + 2048
end = swap + 131072
if capacity <= end:
    raise ValueError("card too small")
if update and capacity != 124735488:
    raise ValueError("unexpected card capacity")
(out / "limits.h").write_text(f"""
#define FIRST_EBR {start}u
#define ROOT_START {root}u
#define ROOT_END {root+2097152}u
#define LAST_END {end}u
#define SECTORS {capacity}u
#define CRC_MBR 0x{zlib.crc32(meta[:512]):08x}u
#define CRC_UJ 0x{zlib.crc32(meta[512:]):08x}u
""")

def replace(src, old, new):
    if src.count(old) != 1:
        raise ValueError("upstream changed: " + old)
    return src.replace(old, new)

# The upstream installer targets a little-endian Ultrix CPU. UART and SPI
# pack the first byte into bits 7:0 even on the BE CPU. PMX2 fields are LE.
s = (fw / "sd_install_uart.c").read_text()
s = replace(s, '#include "boot_image.h"', '''#include "boot_image.h"
#include "limits.h"
#ifndef __MIPSEB__
#error Expected a big-endian CPU
#endif
static inline uint32_t SWAP(uint32_t x)
{
    x = (x >> 16) | (x << 16);
    __asm__("" : "+r"(x));
    return ((x & 0xff00ff00u) >> 8) | ((x & 0x00ff00ffu) << 8);
}
''')
s = replace(s, '=UART[6];', '=SWAP(UART[6]);')
s = replace(s, 'words[3]=boot_crc(p+4,8);', '''for(i=0;i<3;i++)words[i]=SWAP(words[i]);
    words[3]=SWAP(boot_crc(p+4,8));''')
s = replace(s, 'op=header[0]&255;', '''for(i=0;i<3;i++)header[i]=SWAP(header[i]);
    op=header[0]&255;''')
s = replace(s, 'crc=boot_crc_word(crc,input[i]);', 'crc=boot_crc_word(crc,SWAP(input[i]));')
s = replace(s, 'count=input[0];', 'count=SWAP(input[0]);')
s = replace(s, 'crc=boot_crc_word(crc,check[j]);', 'crc=boot_crc_word(crc,SWAP(check[j]));')
s = replace(s, 'if(!ready){', '''if(op==0x44 && !length && !lba) {
        /* Return to HG, leaving the BIOS environment and Flash alone. */
        if(*(volatile uint32_t *)0xbfc000f0u!=HG_BIOS_ROM_TAG) {
            reply(op,seq,HG_BOOT_RANGE,0);return;
        }
        reply(op,seq,0,HG_BIOS_ROM_TAG);
        while(!(UART[0]&1)){}
        UART[2]=UART_SET_SPEED|1;
        ((void (*)(unsigned))0xbfc000f4u)(0x08000000u);
        return;
    }
    if(!ready){''')
s = replace(s, 'if(op==HG_SD_INSTALL &&', '''if(op==0x43 && length==4) {
        /* Read-only preflight, compare every word including all gaps. */
        count=SWAP(input[0]);
        if(!count || count>4096 || lba<FIRST_EBR || lba>=LAST_END || count>LAST_END-lba) {
            reply(op,seq,HG_BOOT_RANGE,0);return;
        }
        for(i=0;i<count;i++) {
            int error=sd_read_sector(card,lba+i,(uint8_t *)check);
            if(error){reply(op,seq,0x100u+error,0);return;}
            for(unsigned j=0;j<SECTOR/4;j++)if(check[j]){
                reply(op,seq,0,lba+i);return;
            }
        }
        reply(op,seq,0,0);return;
    }
    if(op==HG_SD_INSTALL &&''')
s = replace(s, 'if(op==HG_SD_HASH) {', '''/* Data commands can only reach the new EFS. No metadata writes. */
    if(lba<ROOT_START || lba>=ROOT_END || count>ROOT_END-lba){
        reply(op,seq,HG_BOOT_RANGE,0);return;
    }
    if(op==HG_SD_HASH) {''')
s = replace(s, 'for(message=ready?', '''if(ready)ready=card.sectors==SECTORS &&
        sd_read_sector(&card,0,(uint8_t *)check)==0 && boot_crc((uint8_t *)check,512)==CRC_MBR &&
        sd_read_sector(&card,1,(uint8_t *)check)==0 && boot_crc((uint8_t *)check,512)==CRC_UJ;
    for(message=ready?''')
if update:
    with (out/"limits.h").open("a") as limits:
        limits.write("#define P20_COPY 0x45u\n")
        # Use the verified RAM map only as a list of possible offsets.
        # The updater compares both images directly before using a hint.
        view = (out.parent/"edit/view.bin").read_bytes()
        nr, = struct.unpack_from(">I",view)
        runs = struct.iter_unpack(">III",view[4:4+12*nr])
        offsets = sorted({s-d for d,s,n in runs if d+128 <= s < 2097152})
        limits.write("#define COPY_OFFSETS " + ",".join(map(str,offsets)) + "\n")
        for lba in (1273856, start, root+2097152):
            crc = zlib.crc32(record(lba))
            limits.write(f"#define CRC_{lba} 0x{crc:08x}u\n")
            s = replace(s, "for(message=ready?", f"""if(ready)ready=
        sd_read_sector(&card,{lba},(uint8_t *)check)==0 &&
        boot_crc((uint8_t *)check,512)==CRC_{lba};
    for(message=ready?""")
    s = replace(s, "if(op==HG_SD_INSTALL &&",
                Path("hexy/sd/p20-copy.inc").read_text() + "\n    if(op==HG_SD_INSTALL &&")
    s = replace(s, '"SD INSTALL UART READY', '"P20 UPDATE UART READY')
burst = replace((bios/"sd_burst.c").read_text(), "*to++=HEXY_BURST_READ(5);",
                "*to++=SWAP(HEXY_BURST_READ(5));")
(out / "installer.c").write_text(s + "\n" + burst)

def run(*cmd, **kw):
    subprocess.run(cmd, check=True, **kw)

run("cc", "-O2", bios/"tools/gen-crc32.c", "-o", out/"gen-crc")
with (out/"crc32_table.h").open("wb") as f:
    run(out/"gen-crc", stdout=f)
flags = ("-EB -march=mips2 -mabi=32 -msoft-float -mno-abicalls -fno-pic -G0 "
         "-ffreestanding -fno-builtin -fno-stack-protector -O2 -Wall -Wextra -Werror "
         "-ffunction-sections -fdata-sections -DHEXY_SDBOOT -DHEXY_SDHC_ONLY "
         "-DHEXY_SD_ULTRIX -DHEXY_DOCK -DHEXY_STAGE2 -DHEXY_SDWRITE -DHEXY_SD_BURST "
         "-DHEXY_SD_INSTALL -std=gnu99").split()
objs = []
for file in [fw/"sd_install_uart_start.S", out/"installer.c", bios/"sd_readonly.c",
             bios/"boot_image.c"]:
    obj = out/(file.stem+".o")
    run(cc, *flags, "-I", fw, "-I", bios, "-I", out, "-c", file, "-o", obj)
    objs.append(obj)
run(cc.with_name("mips64-elf-ld"), "-EB", "-m", "elf32ebmip", "--gc-sections",
    "--defsym", "smoke_address=0x80f00000", "-T", pmax/"tests/sdboot_uart_payload.ld",
    "-o", out/"installer.elf", *objs)
for tool in (["scan","p20-update"] if update else ["scan"]):
    run("cc","-std=c99","-O2","-Wall","-Wextra","-Werror","-DHEXY_TANG_HOST","-fobjc-arc",
        "-I",host,"-I",out,f"hexy/sd/{tool}.c",host/"dock-transport.c",host/"dock_uart_macos.m",
        "-framework","Foundation","-framework","IOKit","-framework","IOUSBHost","-o",out/tool)

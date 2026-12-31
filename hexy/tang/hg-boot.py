"""Add the volatile IRIX launch stub for the HexyCore HG monitor."""
from pathlib import Path
import argparse
import struct
w = lambda *values: struct.pack(">"+len(values)*"I", *values)
parser = argparse.ArgumentParser()
parser.add_argument("elf", type=Path)
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--multi", action="store_true")
mode.add_argument("--rescue", action="store_true")
mode.add_argument("--repair-root", action="store_true",
                  help="boot single-user from sd0p20 with rootrw=1 for bcheckrc and fsck -g")
args = parser.parse_args()
src = args.elf
image = bytearray(src.read_bytes())
if image[:7]!=b'\x7fELF\1\2\1' or struct.unpack_from('>II',image,24)!=(0x80020000,52):
    raise ValueError("IP63 ELF")
if struct.unpack_from('>HH',image,42)!=(32,1) or any(image[84:116]):
    raise ValueError("expected one header with padding")
# HG sets bootinfo, BEV and clears BSS. The stub supplies the BIOS argv and envp.
base=0x80f00000
if 0x80020000 + struct.unpack_from(">I",image,72)[0] > base:
    raise ValueError("kernel overlaps HG entry stub")
code = w(0x3c0880f0, 0x25050100, 0x25060108, 0x24040001, 0x00003821,
         0x3c088002, 0x01000008, 0x00000000)
rootrw = b'rootrw=1\0' if args.repair_root else b'rootrw=0\0' if args.multi else b''
stub=code.ljust(256,b'\0')+w(base+0x120,0,base+0x130,base+0x140,base+0x150 if rootrw else 0,0)
stub=stub.ljust(0x120,b'\0')+(b'ram:/unix\0' if args.rescue else b'sd0p20:/unix\0')
stub=stub.ljust(0x130,b'\0')+b'kernname=/unix\0'
stub=stub.ljust(0x140,b'\0')+(b'initstate=2\0' if args.multi else b'initstate=s\0')
if rootrw:
    stub=stub.ljust(0x150,b'\0')+rootrw
image.extend(bytes(-len(image)%4096))
image[24:28]=w(base)
image[44:46]=b'\0\2'
image[84:116]=w(1,len(image),base,base,len(stub),len(stub),5,4096)
image.extend(stub)
src.with_name("hg.elf").write_bytes(image)

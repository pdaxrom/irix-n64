"""Offline layout for the captured HexyCore MBR and EBR chain. No device I/O."""
import hashlib
import os
from pathlib import Path
import struct

sd = Path("out/ip63/sd-ido")
old = sd / "layout"
new = sd / "planned"
new.mkdir(exist_ok=True)
full = Path(os.environ.get("IP63_FULL_DIR", "out/ip63/full-v2"))
rc = Path(os.environ.get("IP63_FULL_SOURCE", "out/ip63/peripherals/rc4"))
# Leave the original MBR forks, FAT, Ultrix and UJ11 disk images intact.
ebr20 = 4194304
root = ebr20 + 2048
ebr21 = root + 2097152
swap = ebr21 + 2048
end = swap + 131072

def require(value, why):
    if not value:
        raise ValueError(why)

def record(b, pos):
    return struct.unpack_from("<B3xII", b, 446 + 16*pos + 4)

def pack(kind, start, length):
    return struct.pack("<B3sB3sII", 0, b"\xfe\xff\xff", kind, b"\xfe\xff\xff", start, length)

def sector(b):
    require(len(b) == 512 and b[-2:] == b"\x55\xaa", "boot record")
    return bytearray(b)

meta = (old / "mbr-0-1.bin").read_bytes()
mbr = sector(meta[:512])
uj = meta[512:]
require(uj[:8] == b"UJ11SD\0\0", "UJ11SD")
ver, offset, step, n = struct.unpack_from("<4H",uj,8)
require((ver, offset, step, n) == (1,64,32,11), "UJ11SD table")
capacity, = struct.unpack_from("<I",uj,24)
require(end <= capacity, "capacity")
for i in range(n):
    start, length = struct.unpack_from("<II", uj, offset + step*i + 8)
    require(start + length <= ebr20, "UJ11SD collision")
require(record(mbr,0) == (6,2048,32768), "p1")
kind, base, count = record(mbr,3)
require((kind,base,count) == (15,40959,2283521) and base+count <= ebr20, "p4")
lba = base
records = {}
for i in range(5,20):
    b = sector((old / f"ebr-{lba}.bin").read_bytes())
    kind, offset, blocks = record(b,0)
    require(kind and offset and blocks and lba + offset + blocks <= base+count, f"p{i}")
    print(i,lba,hex(kind),lba+offset,blocks)
    require(lba not in records, "EBR cycle")
    records[lba] = b
    if i == 19:
        require((lba,kind,offset,blocks) == (1273856,0xa5,2048,1048576), "last p19")
        require(b[462:510] == bytes(48), "p19 already linked")
    else:
        ext, off, length = record(b,1)
        require(ext == 15 and off and length, "broken EBR")
        lba = base + off
# Only the size in the MBR and the empty link in the *last* EBR change.
struct.pack_into("<I",mbr,506,end-base)
records[lba][462:478] = pack(15, ebr20-base, ebr21-ebr20)
for addr, kind, blocks in ((ebr20,0x83,2097152),(ebr21,0x82,131072)):
    b = sector(bytes(510)+b"\x55\xaa")
    b[446:462] = pack(kind,2048,blocks)
    if addr == ebr20:
        b[462:478] = pack(15,ebr21-base,end-ebr21)
    records[addr] = b
records[0] = mbr
(old / "mbr.bin").write_bytes(meta[:512])
for address in (ebr21,ebr20,0,lba):
    path = new / f"lba-{address}.bin"
    path.write_bytes(records[address])
    print(address, hashlib.sha256(records[address]).hexdigest())
print("root",root,2097152,"swap",swap,131072)

# For Verilator only. Keep unrelated user data off the model. Insert the
# tested BE BIOS into a synthetic FAT partition, preserving the real p1 size.
with (rc/"card.img").open("rb") as f:
    f.seek(2048*512)
    fat = bytearray(f.read(32768*512))
struct.pack_into("<H", fat, 19,32768)
struct.pack_into("<I", fat, 32,0)
bps, spc, res, nf, entries, _, _, fs = struct.unpack_from("<HBHBHHBH", fat,11)
require(bps == 512 and spc == 4, "FAT geometry")
directory = (res + nf*fs)*bps
data = directory + ((entries*32+bps-1)//bps)*bps
found = set()
for i in range(entries):
    offset = directory+i*32
    name = bytes(fat[offset:offset+11])
    if name not in (b"HEXYBE  CFG",b"SD0P2   ENV"):
        continue
    found.add(name)
    if name == b"SD0P2   ENV":
        fat[offset:offset+11] = b"SD0P20  ENV"
    else:
        cluster, = struct.unpack_from("<H",fat,offset+26)
        pos = data+(cluster-2)*spc*bps
        cfg = b"sd0p20:/unix\n"
        require(fat[pos:pos+12] == b"sd0p2:/unix\n", "existing CFG")
        fat[pos:pos+len(cfg)] = cfg
        struct.pack_into("<I",fat,offset+28,len(cfg))
require(len(found) == 2, "synthetic BIOS arguments")
(full / "sim").mkdir(exist_ok=True)
with (full / "sim" / "sd-test.img.new").open("wb") as disk:
    disk.truncate(end*512)
    for address,b in records.items():
        disk.seek(address*512)
        disk.write(b)
    disk.seek(2048*512)
    disk.write(fat)
    disk.seek(root*512)
    with (full/"root.efs").open("rb") as src:
        while chunk := src.read(1048576):
            if chunk.count(0) == len(chunk):
                disk.seek(len(chunk),1)
            else:
                disk.write(chunk)
    require(disk.tell() == ebr21*512, "1 GiB rootfs")
(full / "sim" / "sd-test.img.new").replace(full / "sim" / "sd-test.img")

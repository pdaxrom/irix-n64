"""Read-only check of the regular file used by the Tang SD model."""
from pathlib import Path
from struct import unpack_from
import sys

auto_be = sys.argv[1:2] == ["--auto-be"]
image, root, bios = map(Path, sys.argv[2:] if auto_be else sys.argv[1:])
def check(ok, why):
    if not ok:
        raise SystemExit(why)

check(image.is_file() and image.stat().st_size==48*1024**2, "expected a 48 MiB image file")
disk = image.read_bytes()
check(disk[510:512]==b"\x55\xaa", "no MBR signature")
for entry in (0,1):
    boot,kind,lba,count = unpack_from("<B3xB3xII",disk,446+entry*16)
    if entry==0:
        check((boot,kind,lba,count)==(128,6,2048,63488), "wrong p1")
        fat = disk[lba*512:(lba+count)*512]
    else:
        check((boot,kind,lba,count)==(0,131,65536,32768), "wrong p2")
        check(disk[lba*512:]==root.read_bytes(), "wrong root EFS")
bps,spc,res,nf,entries,_,_,fs = unpack_from("<HBHBHHBH",fat,11)
check(bps==512 and spc==4 and fs and nf, "unexpected FAT BPB")
start=(res+nf*fs)*bps
data=start+((entries*32+bps-1)//bps)*bps
unit=bps*spc
prefix = b"HEXYLE  " if auto_be else b"HEXYBE  "
files={prefix+b"BIN":bios.read_bytes(), prefix+b"CFG":b"sd0p2:/unix\n",
       b"SD0P2   ENV":b"kernname=/unix\ninitstate=s\n"}
for off in range(start,start+entries*32,32):
    name=fat[off:off+11]
    if auto_be:
        check(name not in (b"HEXYBE  BIN", b"ULTRIX3 LDR"), "unexpected second boot image")
    if name not in files:
        continue
    cluster,size=unpack_from("<HI",fat,off+26)
    result=bytearray()
    seen=set()
    while cluster<0xfff8:
        pos=data+(cluster-2)*unit
        check(cluster>=2 and cluster not in seen and pos+unit<=len(fat), "bad FAT chain")
        seen.add(cluster)
        result.extend(fat[pos:pos+unit])
        cluster=unpack_from("<H",fat,res*bps+2*cluster)[0]
    if name == prefix+b"BIN":
        check(result[:size] == files.pop(name),
              f"card BIOS differs from {bios}. Rebuild card.img with bash run.sh prepare")
    else:
        check(result[:size]==files.pop(name), f"wrong file: {name!r}")
check(not files, f"missing FAT files: {list(files)}")
print("IP63 PASS MBR, FAT16 BIOS/CFG/ENV, byte-identical EFS")

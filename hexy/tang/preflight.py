"""Read-only BOOTSD check of the installed p20 card and FAT16 BIOS."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

def check(value, reason):
    if not value:
        raise ValueError(reason)

def sha(data):
    return hashlib.sha256(data).hexdigest()

o32 = sys.argv[-1:] == ["--o32"]
dual = o32 or sys.argv[-1:] == ["--dual"]
if dual:
    sys.argv.pop()
dest = Path(sys.argv[1])
dest.mkdir(exist_ok=False)
source = Path("out/ip63/sd-ido/published")
loader = "../pmax/build/tang-dock/uart-boot"
def read(start, count, label):
    p = dest / (label + ".bin")
    s = subprocess.check_output([loader,"--sd","dock:FactoryAIOT Pro","read",str(start),str(count),p])
    check(b"BOOTSD v2, SDHC/SDXC" in s and p.stat().st_size==512*count, label)
    return p.read_bytes()

files = sorted(source.glob("after-*.bin"))
check(len(files)==29,"physical reference")
image = None
if len(sys.argv) > 2:
    root = Path(sys.argv[2])
    image = root.open("rb")
    check(hashlib.file_digest(image,"sha256").hexdigest() ==
          (root.parent/"root.sha256").read_text().split()[0], "local EFS SHA-256")
for file in files:
    buf = file.read_bytes()
    lba = int(file.stem.split("-")[1])
    if image and 4196352 <= lba < 6293504:
        image.seek((lba-4196352)*512)
        buf = image.read(len(buf))
    check(buf == read(lba,len(buf)//512,file.stem),f"card differs at {lba}")
if image:
    image.close()
print("PASS BOOTSD v2, 29 ranges incl. MBR, UJ11, p5-p21 EBR chain, p20 samples, p21 ends")
vbr = (dest/"after-2048.bin").read_bytes()
bps,spc,res,nfat,entries,capacity,_,fs = struct.unpack_from("<HBHBHHBH",vbr,11)
check((bps,spc,res,nfat,entries,capacity,fs)==(512,1,1,2,512,32768,128),"FAT16 geometry")
base = 2048
data = res + fs*nfat + entries//16
meta = read(base,data,"fatmeta")
check(meta[:512]==vbr and meta[512:129*512]==meta[129*512:257*512],"FAT16 mirrors")
print("FAT metadata SHA256",sha(meta))
def file_bytes(d):
    length, = struct.unpack_from("<I",d,28)
    cluster, = struct.unpack_from("<H",d,26)
    check(length<=2**20,"unexpected file length")
    chain=[]
    while len(chain)*512<length:
        check(2<=cluster<capacity-data+2 and cluster not in chain, "cluster range")
        chain.append(cluster)
        cluster, = struct.unpack_from("<H",meta,512+2*cluster)
    result=bytearray()
    while chain:
        first=chain.pop(0)
        count=1
        while chain and chain[0]==first+count:
            chain.pop(0)
            count+=1
        result.extend(read(base+data+first-2,count,f"cluster-{first}"))
    return bytes(result[:length])

expected = {b"HEXYBE.BIN": "b62b234a2100cb8bf54f86bffd29b5ef0b3bda9a2a6032e091c1248455cd77ae"}
if dual:
    expected = {
        b"HEXYBE.BIN": "33ffa90aafd36209891664fdfbee201b56e93b0a938b6471c9437d2922c8f124",
        b"HEXYLE.BIN": "13fdce64265db4f953a4256f01a3cdaddfe7ef14b328d189c9f8dbad728e1864",
        b"PMAXLE.CFG": sha(b"sd0p18:/vmunix\nauto=15\n"),
        b"SD0P18.ENV": sha(b"initstate=2\n"),
    }
    saved = Path("out/ip63/tang11/dual96/post.meta")
    if o32:
        saved = Path("out/ip63/tang11/bios-env/post.meta")
        check(sha(meta) == "1ae81654c53b049012992d597c2a6183e53b4a58a4a46f2cea2384ac45ec9d8b",
              "O32 FAT metadata")
        expected[b"HEXYLE.BIN"] = "46cce182b962b2ae7a35657f29519098d66d652df310d325f05fde6fd3e7af26"
        expected[b"HEXYBE.BIN"] = "649b696549e60837000f8d3875c65424e1eddc6a9cbb3658ded282ac02c62954"
    check(meta == saved.read_bytes(), "FAT16 changed")
seen=set()
for off in range((res+nfat*fs)*512,data*512,32):
    d=meta[off:off+32]
    if d[0]==0: break
    name=d[:8].rstrip()+b'.'+d[8:11].rstrip()
    if name not in expected and name not in (b'HEXYBE.CFG', b'PMAXBE.CFG', b'SD0P20.ENV'): continue
    buf=file_bytes(d)
    (dest/name.decode()).write_bytes(buf)
    print(name.decode(),len(buf),sha(buf))
    if name in expected:
        check(name not in seen and sha(buf)==expected[name], f"unexpected {name!r}")
        seen.add(name)
    if name.endswith(b'.CFG'):
        print("timer", [x for x in buf.splitlines() if x.startswith(b"auto=")])
check(seen == set(expected),"missing boot files")
print("PASS dual BIOS and unchanged startup settings" if dual else "PASS HEXYBE.BIN matches new Verilator BIOS")

"""Check the EFS boot path with only sectors returned by BOOTSD."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

first, end = 4196352, 6293504
parser = argparse.ArgumentParser()
parser.add_argument("--read", action="store_true", help="fetch sectors from the Tang in HG")
layout = parser.add_mutually_exclusive_group()
layout.add_argument("--te0", action="store_true", help="check installed 12290018 layout")
layout.add_argument("--dma", action="store_true", help="check installed 12291505 layout")
layout.add_argument("--power", action="store_true", help="check installed 12292043 layout")
args = parser.parse_args()
base = Path("out/ip63/tang11") / ("power-sd" if args.power else "dma-sd" if args.dma
                                 else "te0-sd" if args.te0 else "multi-sd")

def check(ok, what):
    if not ok:
        raise ValueError(what)

def sha(data):
    return hashlib.sha256(data).hexdigest()

def verify_power_ranges(ranges):
    # The SD captures above are compared to the staged image by fetch().
    # Compare both local snapshots to prove that those captures cover
    # every change, including the EFS metadata and the indirect table.
    count = 0
    with (base.parent/"dma-sd/root.efs").open("rb") as old, (base/"root.efs").open("rb") as new:
        for f, expected in ((old, "711b3dfb096b16d72e2da493653ef02743dd5ce738ab94a87003afb3a01f9cdb"),
                            (new, "58f8808cc767da828c520be1411b16c4c342bf547e6770307a7bb7070e68d467")):
            check(hashlib.file_digest(f,"sha256").hexdigest() == expected, "unexpected EFS snapshot")
            f.seek(0)
        for offset in range(0,end-first,128):
            a,b = old.read(65536),new.read(65536)
            if a == b:
                continue
            for i in range(0,len(a),512):
                if a[i:i+512] != b[i:i+512]:
                    sector = offset + i//512
                    check(any(s <= sector < s+n for s,n in ranges), f"unread change {sector}")
                    count += 1
    check(count == 3521, "unexpected changed sector count")
    print("PASS independent BOOTSD readback covers all",count,"changed sectors")

def fetch(offset, count):
    lba = first + offset
    check(first <= lba < end and 0 < count <= end-lba, "outside p20")
    p = base / "readback" / f"{lba}.bin"
    if args.read:
        reply = subprocess.check_output(["../pmax/build/tang-dock/uart-boot", "--sd",
                    "dock:FactoryAIOT Pro", "read", str(lba), str(count), p])
        check(b"BOOTSD v2, SDHC/SDXC" in reply and b"PASS:" in reply, lba)
    data = p.read_bytes()
    check(len(data) == count * 512, lba)
    with (base/"root.efs").open("rb") as image:
        image.seek(offset * 512)
        check(data == image.read(len(data)), f"readback mismatch LBA {lba}")
    print("PASS BOOTSD", lba, count, "sectors", flush=True)
    return data

if args.read:
    (base/"readback").mkdir(mode=0o700)

with tempfile.TemporaryDirectory(dir=base) as tmp:
    card = Path(tmp)/"readback.img"
    # The PMAX parser must resolve /unix from an initially empty sparse
    # disk. No bytes from either host EFS are copied into the sparse disk.
    with card.open("wb") as disk:
        disk.truncate(6426624*512)
        metadata = sorted((base/"after").glob("after-*.bin"))
        check(len(metadata) == 29, "missing preflight")
        for p in metadata:
            lba = int(p.stem.split("-")[1])
            if first <= lba < end:
                continue
            data = p.read_bytes()
            check(data == (base/"before"/p.name).read_bytes(), f"metadata LBA {lba}")
            disk.seek(lba*512)
            disk.write(data)
        files = ["fatmeta.bin", "HEXYBE.BIN"]
        if args.dma or args.power:
            files += ["HEXYLE.BIN", "PMAXLE.CFG", "SD0P18.ENV"]
        for name in files:
            check((base/"before"/name).read_bytes() == (base/"after"/name).read_bytes(), name)
        # Includes the indirect extent table, root directory and all
        # sectors needed by the PMAX loader, including its final read.
        ranges = [(0,4169)]
        if args.power:
            ranges = [(0,637), (648192,3547)]
        elif args.dma:
            ranges = [(0,637), (339784,1), (678937,1), (644096,3601)]
        elif args.te0:
            ranges = [(0,637), (339784,1), (678937,1), (640000,3589)]
        for offset,count in ranges:
            boot = fetch(offset,count)
            disk.seek((first+offset)*512)
            disk.write(boot)
    kernel = (base/"unix.sd").read_bytes()
    if args.power:
        check(sha(kernel) == "0966c811d63d8b1b40540cdeb21b2a9cb2d1a89cd50a96a13ea040326f8f2f9e",
              "expected IP63 12292043")
        check(boot.startswith(kernel), "kernel content")
        verify_power_ranges(ranges)
    elif args.dma or args.te0:
        if args.dma:
            check(sha(kernel) == "75848c5f56e73f0271dd190abeda63106a52734eff7c26dffd340af31d7ee552",
                  "expected IP63 12291505")
            offsets = [3546,3597]
            source = base.parent/"dual96/multi/root.efs"
        else:
            check(sha(kernel) == "ff9c940c9adbeecf83df46324344f382a22ab48fa644eab25289be1c23d707b8",
                  "expected IP63 12290018")
            offsets = [3535,3586]
            source = "out/ip63/te0/multi/root.efs"
        check(boot.startswith(kernel), "kernel content")
        for offset,path in zip(offsets, ["/sbin/hxcheck", "/usr/include/sys/hx.h"]):
            file = subprocess.check_output(["out/macos-efs/efscat",source,path])
            check(boot[offset*512:offset*512+len(file)] == file,path)
            print("PASS",path,len(file),"bytes")
    else:
        check(sha(kernel) == "451e0417946cb739e0a7e65d6509c90662d407e41dc750ff706dd8f5d0201159",
              "expected IP63 12281624")
        check(boot[637*512:637*512+len(kernel)] == kernel, "kernel content")
    checker = base/"check" if args.dma or args.power else "out/ip63/sd-ido/check"
    result = subprocess.check_output([checker,card,base/"unix.sd"])
    print(result.decode().splitlines()[-1])
    print("PASS /unix SHA-256",sha(kernel))

for offset, path, image in [
    (4248, "/etc/inittab", "out/dev/usb-irix65/irix.efs"),
    (4209, "/etc/init.d/network", base/"root.efs"),
    (4246, "/etc/config/netif.options", base/"root.efs"),
    (34174, "/usr/etc/proclaim", base/"root.efs"),
    (598074, "/sbin/getty", base/"root.efs"),
    (598547, "/sbin/init", base/"root.efs"),
]:
    file = subprocess.check_output(["out/macos-efs/efscat",image,path])
    data = fetch(offset,(len(file)+511)//512)
    check(data[:len(file)] == file,path)
    print("PASS",path,len(file),"bytes")

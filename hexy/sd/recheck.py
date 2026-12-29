"""Replay the physical BOOTSD metadata readback against the verified EFS offline."""
from pathlib import Path
import hashlib
import subprocess
import tempfile

base = Path("out/ip63/sd-ido")
archive = base / "published"
efs = base.parent / "full-v2/root.efs"
kernel = base.parent / "peripherals/rc4/unix.sd"

def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def snapshot(label):
    return {int(p.stem.split("-")[1]): p.read_bytes()
            for p in archive.glob(f"{label}-*.bin")}

before, after = snapshot("before"), snapshot("after")
require(len(before) == 29 and before.keys() == after.keys(), "incomplete capture")
changes = {i for i in before if after[i] != before[i]}
require(changes == {0, 1273856, 4194304, 6293504}, "unexpected metadata change")
for addr in changes:
    require(after[addr] == (base / f"planned/lba-{addr}.bin").read_bytes(), addr)
require(before[0] + before[1] == (base/"layout/mbr-0-1.bin").read_bytes(), "MBR or UJ11SD")
for path in (base / "layout").glob("ebr-*.bin"):
    require(before[int(path.stem.split("-")[1])] == path.read_bytes(), path)
for addr, span in [(0,range(506,510)),(1273856,range(462,478))]:
    diff = {i for i in range(512) if before[addr][i] != after[addr][i]}
    require(diff.issubset(span), "old partition metadata")
    print(f"Changed bytes at LBA {addr}", sorted(diff), flush=True)
require(efs.stat().st_size == 1 << 30, "size")
require((base/"verify.log").read_text().splitlines()[-1].startswith(
    "UART VERIFIED 2097152/2097152 sectors (image offset 2097152,"), "full SD verification")
with tempfile.TemporaryDirectory(dir=base) as work:
    bios = Path("../pmax/bios")
    check = Path(work) / "check"
    (Path(work)/"limits.h").write_text(
        "#define ROOT_START 4196352u\n#define ROOT_END 6293504u\n#define SECTORS 124735488u\n")
    subprocess.run(["cc","-std=c99","-O2","-Wall","-Wextra","-Werror",
                    "-DTANG_MIPS2=1","-DTANG_R4K=1","-DTANG_HW_FPU=1",
                    "-iquote",work,"-I",bios,"-I","../pmax/firmware/tang-boot",
                    "hexy/sd/check.c",bios/"source.c",bios/"efs.c",bios/"ufs1.c",
                    bios/"myfpga_partitions.c",bios/"image.c","-o",check],check=True)
    disk = Path(work) / "metadata-and-efs.img"
    with disk.open("w+b") as out, efs.open("rb") as src:
        out.truncate(124735488*512)
        out.seek(4196352*512)
        sha = hashlib.sha256()
        while block := src.read(1 << 20):
            sha.update(block)
            if block.count(0) == len(block):
                out.seek(len(block),1)
            else:
                out.write(block)
        require(sha.hexdigest() == (efs.parent/"root.sha256").read_text().split()[0], "EFS SHA")
        for addr, data in after.items():
            out.seek(addr*512)
            if 4196352 <= addr < 6293504:
                require(out.read(len(data)) == data, "p20 sample")
            else:
                out.write(data)
    actual = subprocess.check_output([check, disk, kernel])
    require(actual == (base/"check-v2.log").read_bytes(), "BIOS partition scan")
    print(actual.decode(), end="")

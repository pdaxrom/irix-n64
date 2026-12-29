"""Create a fixed-length /unix update for the captured EFS. No device I/O."""
import hashlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

def check(ok, why):
    if not ok:
        raise ValueError(why)

def sha(data):
    return hashlib.sha256(data).hexdigest()

src = Path("out/ip63/full-v2")
base = Path("out/ip63/tang11")
out = base / sys.argv[1]
out.mkdir(exist_ok=False)
old = (base/"before/unix").read_bytes()
sector = (base/"before/unix-blocks.bin").read_bytes()
check(sha(old) == "154f465ee37819646cffa2c791337adb5aad11134caa0f63f127c9bba625e4c3", "backup")
check(len(sector)==3507*512 and sector.startswith(old), "extent")
check(len(old)==1795164, "length")
kernel = (base/sys.argv[2]/"unix.sd").read_bytes()
check(1_700_000<=len(kernel)<=len(old), "new ELF must fit existing inode")
# Trailing zero padding is outside all loadable segments.
new = kernel.ljust(len(old), b"\0")
blocks = new + sector[len(old):]
(out/"unix.sd").write_bytes(new)
(out/"unix-blocks.bin").write_bytes(blocks)
image = out / "root.efs"
shutil.copyfile(src/"root.efs", image)
with image.open("r+b") as f:
    check(hashlib.file_digest(f,'sha256').hexdigest()==(src/"root.sha256").read_text().split()[0],"base EFS")
    f.seek(637*512)
    check(f.read(len(sector))==sector, "card must match EFS extent and final sector padding")
    f.seek(637*512)
    f.write(new)
    f.seek(0)
    digest = hashlib.file_digest(f,"sha256").hexdigest()
cat = Path("out/macos-efs/efscat")
check(subprocess.check_output([cat,image,"/unix"])==new,"EFS /unix")
subprocess.run([cat,"--check-o32",image],check=True)
with tempfile.TemporaryDirectory(dir=out) as temp:
    # Reconstruct only MBR/EBRs and EFS, using the read-only BOOTSD capture.
    sd = Path(temp)/"card.img"
    with sd.open("w+b") as f:
        f.truncate(6426624*512)
        for p in (base/"before").glob("after-*.bin"):
            i = int(p.stem.split("-")[1])
            if 4196352<=i<6293504 or i>=6426624:
                continue
            f.seek(i*512)
            f.write(p.read_bytes())
        f.seek(4196352*512)
        with image.open("rb") as ef:
            while buf:=ef.read(1<<20):
                if buf.count(0)==len(buf):
                    f.seek(len(buf),1)
                else:
                    f.write(buf)
    subprocess.run(["out/ip63/sd-ido/check",sd,out/"unix.sd"],check=True)
files=(src/"files.sha256").read_text()
check(files.count(sha(old)+"  /unix\n")==1, "manifest")
(out/"files.sha256").write_text(files.replace(sha(old)+"  /unix\n",sha(new)+"  /unix\n"))
(out/"root.sha256").write_text(digest+"  root.efs\n")
for name,d in [("candidate",kernel),("unix.sd",new),("unix-blocks.bin",blocks)]:
    print(name,len(d),sha(d))
print("root.efs",digest)

"""Private read-only simulator fixture with the actual multi-user IDO tools."""
import mmap
from pathlib import Path
import shutil
import struct
import subprocess
import sys

src, guest, dest = map(Path, sys.argv[1:])
if not src.is_file() or not guest.is_file() or src.stat().st_size != 1024**3:
    raise SystemExit("expected a regular 1 GiB multi-user EFS image and the O32 test executable")
init = subprocess.check_output(["out/macos-efs/efscat", src, "/sbin/init"])
program = guest.read_bytes()
if not program.startswith(b"\x7fELF\1\2") or len(program) > len(init):
    raise SystemExit("unexpected O32 fixture")
start = 65536
with src.open("rb") as ef, dest.open("xb") as sd:
    with mmap.mmap(ef.fileno(), 0, access=mmap.ACCESS_READ) as raw:
        pos = raw.find(init)
        if pos < 0 or pos%512 or raw.find(init, pos+1) != -1:
            raise SystemExit("fixture requires exactly one contiguous copy of /sbin/init")
    sd.seek(462)
    sd.write(struct.pack("<4xB3xII", 0x83, start, src.stat().st_size//512))
    sd.seek(510)
    sd.write(b"\x55\xaa")
    sd.seek(start*512)
    shutil.copyfileobj(ef, sd, length=1024*1024)
    sd.seek(start*512+pos)
    sd.write(program.ljust(len(init), b"\0"))

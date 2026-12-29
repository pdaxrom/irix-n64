"""Check the shipped O32 guest payload and its dynamic dependencies."""
import collections
import re
import runpy
import struct
import subprocess
import sys
from pathlib import Path

pmax, readelf, cat = sys.argv[1:]
decode = runpy.run_path(str(Path(pmax)/"tools/irix-audit.py"))["decode"]
base = Path("out/dev/irix65")
programs = []
libs = set()
needed = set()
counts = collections.Counter()

def require(value, why):
    if not value:
        raise SystemExit(why)

def elf(path):
    data = path.read_bytes()
    require(data[:7] == b"\x7fELF\x01\x02\x01", f"{path}: not ELF32 BE")
    _, machine, _, entry, ph, sh, flags, _, ps, pn, ss, sn, _ = struct.unpack_from(">HH5I6H",data,16)
    require(machine==8 and flags & 0xf0000020 == 0x10000000, f"{path}: expected MIPS II o32")
    if path == base/"rld/rld":
        require(any(struct.unpack_from(">3I",data,ph+i*ps)==(1,0,0x0fb60000)
                    for i in range(pn)), "wrong rld base")
        require(0x0fb60000<=entry<0x0fb62000, "wrong rld entry")
        # rld merges .rodata into .text. Inspect all three link inputs below.
        return
    for i in range(sn):
        _, kind, attr, addr, start, size = struct.unpack_from(">6I",data,sh+ss*i)
        if not attr & 4 or kind == 8:
            continue
        require(start+size<=len(data) and size%4==0, f"{path}: malformed code")
        counts["words"] += size//4
        for j,(word,) in enumerate(struct.iter_unpack(">I", data[start:start+size])):
            for group,op in decode(word):
                require(group in ("II","COP1"), f"{path}: {addr+j*4:x} {group} {op}")
                counts[group] += 1

for line in Path("hexy/efs/root.proto").read_text().splitlines():
    if "out/dev/irix65/" not in line and "out/ip63/bin/" not in line:
        continue
    name, _, _, _, src = line.split()
    path = Path(src)
    dest = "/sbin/" if path.parent.name=="bin" else "/lib/"
    require(subprocess.check_output([cat,"out/ip63/root.efs",dest+name])==path.read_bytes(),
            f"{name}: wrong EFS contents")
    headers = subprocess.check_output([readelf,"-lWd",src],text=True)
    needed.update(re.findall(r"\(NEEDED\).*?\[(.*?)\]",headers))
    if dest=="/sbin/":
        require("Requesting program interpreter: /lib/libc.so.1]" in headers,
                f"{name}: wrong interpreter")
        programs.append(name)
    else:
        libs.add(name)
    elf(path)
require(not needed-libs, f"missing libraries: {needed-libs}")
for name in ("entry.o","elfmap.o","rld.o"):
    elf(base/"rld"/name)
elf(Path("out/ip63/o32"))
print("IP63 EFS and O32 PASS",len(programs),"programs",sorted(libs),dict(counts))

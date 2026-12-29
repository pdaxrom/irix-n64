"""Build a read-only, RAM-resident view of a second EFS over verified p20.

mkfs may move every file when /unix grows. Coalesce moved extents and send
only data absent from the original image. Verify the map by reconstructing
every byte on the host before linking it into a one-shot test kernel.
"""
import mmap
from pathlib import Path
import struct
import sys

BLOCK = 512
RAM = 1 << 31
SIZE = 1 << 30

def image(path):
    with path.open("rb") as f:
        if path.stat().st_size != SIZE:
            raise ValueError("expected a full 1 GiB EFS")
        return mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)

def build(old, new, out):
    # hashes only accelerate lookups. Confirm every match using the bytes.
    index = {}
    for pos in range(0, SIZE, BLOCK):
        data = old[pos:pos + BLOCK]
        index.setdefault(hash(data), pos // BLOCK)
    literal = bytearray()
    runs = []
    src = -1
    for pos in range(0, SIZE, BLOCK):
        data = new[pos:pos + BLOCK]
        block = pos // BLOCK
        src += 1
        if src >= SIZE // BLOCK or old[src*BLOCK:(src+1)*BLOCK] != data:
            src = block if old[pos:pos + BLOCK] == data else index.get(hash(data))
            if src is None or old[src*BLOCK:(src+1)*BLOCK] != data:
                src = RAM + len(literal) // BLOCK
                literal += data
        if runs and runs[-1][1] + runs[-1][2] == src:
            runs[-1][2] += 1
        else:
            runs.append([block, src, 1])
    if len(literal) + len(runs) * 12 > 10 << 20:
        raise ValueError("RAM view exceeds the diagnostic kernel budget")
    table = bytearray(struct.pack(">I", len(runs)))
    done = 0
    for dst, src, count in runs:
        table += struct.pack(">III", dst, src, count)
        medium = literal if src & RAM else old
        off = src & ~RAM
        if dst != done:
            raise ValueError("noncontiguous run")
        for i in range(0, count, 2048):
            n = min(count - i, 2048)
            if medium[(off+i)*BLOCK:(off+i+n)*BLOCK] != new[(dst+i)*BLOCK:(dst+i+n)*BLOCK]:
                raise ValueError(f"EFS difference at {dst+i}")
        done += count
    if done * BLOCK != SIZE:
        raise ValueError("short map")
    out.write_bytes(table + literal)
    print(f"Verified {done} sectors, {len(runs)} runs, {len(literal)} bytes from RAM")

if __name__ == "__main__":
    base, target, dest = map(Path, sys.argv[1:])
    with image(base) as old, image(target) as new:
        build(old, new, dest)

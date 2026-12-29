"""Compare physical one-MiB readback groups to FAT baseline and release EFS."""
from pathlib import Path
import re
import sys
import zlib

def read(name):
    data=(Path(name)/"console.bin").read_bytes()
    if b"CARD MATCH INPUT COMPLETE" not in data or b"IP63 SCAN END" not in data:
        raise ValueError("incomplete scan")
    values=re.findall(rb"CRC ([0-9a-f]{8}) ([0-9a-f]{8}) ([0-9a-f]{8})\r",data)
    return [(int(a,16),int(b,16),int(n,16)) for a,b,n in values]

fat=read(sys.argv[1])
if [x[0] for x in fat] != list(range(2048,34816,2048)):
    raise ValueError("FAT extent count")
print("FAT baseline",len(fat),"MiB, retries",fat[-1][2])
if len(sys.argv)>2:
    card=read(sys.argv[2])
    if len(card)!=1040 or any(a[:2]!=b[:2] for a,b in zip(fat,card)):
        raise ValueError("FAT or scan length mismatch")
    with Path(sys.argv[3]).open("rb") as f:
        for i,(lba,crc,_) in enumerate(card[16:]):
            b=f.read(1048576)
            if lba!=4196352+2048*i or len(b)!=1048576 or crc!=zlib.crc32(b):
                raise ValueError(f"EFS group {i} LBA {lba}")
        if f.read(1):
            raise ValueError("extra EFS bytes")
    print("PASS FAT16 16 MiB unchanged, EFS 1024 MiB matches release, retries",card[-1][2])

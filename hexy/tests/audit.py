#!/usr/bin/env python3
"""IP63 BIOS contract, plus an instruction census by input object and symbol."""
import argparse
import bisect
import collections
from pathlib import Path
import runpy
import re
import struct
import subprocess

def check(ok, why):
    if not ok:
        raise SystemExit(why)

def allowed(group, op):
    if group in ("other", "III"):
        return False
    if group == "priv":
        if op.startswith(("mtc0.", "mfc0.")):
            return int(op.split(".")[1]) in (0,1,2,3,4,5,6,8,9,10,11,12,13,14,15,16,30)
        return op in ("tlbp","tlbr","tlbwi","tlbwr","eret",
                      "cache.0","cache.1","cache.16","cache.17","cache.21","cache.25")
    if group == "COP1":
        return "fn" not in op and not op.startswith("rs") and ".l" not in op
    return True

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf", type=Path)
    ap.add_argument("--map", type=Path)
    ap.add_argument("--nm", required=True)
    ap.add_argument("--pmax", type=Path, default=Path("../pmax"))
    ap.add_argument("--baseline", action="store_true")
    ap.add_argument("--report", type=Path, help="all classified operations by object and symbol")
    opt = ap.parse_args()
    decode = runpy.run_path(str(opt.pmax/"tools/irix-audit.py"))["decode"]
    data = opt.elf.read_bytes()
    check(data[:7]==b"\x7fELF\x01\x02\x01", "expected ELF32 big-endian")
    kind, machine, version, entry, ph, sh, flags, eh, ps, pn, ss, sn, _ = struct.unpack_from(">HH5I6H",data,16)
    check((kind,machine,version,eh,ps,ss)==(2,8,1,52,32,40), "bad executable")
    if not opt.baseline:
        check(flags in (0x10000000,0x10000001,0x10001000,0x10001001),"expected static MIPS II O32")
        check(entry==0x80020000, "unexpected kernel entry")
        check(1<=pn<=128 and ph>=52 and ph+pn*ps<=len(data),"invalid program table")
        segments=[]
        code=False
        for i in range(pn):
            typ,off,va,pa,filelen,size,perm,align=struct.unpack_from(">8I",data,ph+ps*i)
            check(typ not in (2,3),"dynamic kernel")
            if typ!=1: continue
            base=va & 0x1fffffff
            check(va>>30==2 and pa in (base,va) and 0x20000<=base<base+size<=0x2f00000,"load window")
            check(filelen<=size and off+filelen<=len(data),"truncated PT_LOAD")
            check(align<=1 or (align&(align-1)==0 and (va-off)%align==0),"alignment")
            check(all(base>=hi or base+size<=lo for lo,hi in segments),"overlapping segments")
            segments.append((base,base+size))
            code |= bool(perm&1 and va<=entry<va+filelen)
        check(code,"entry outside loaded code")
    symbols=[(0,"?")]
    for line in subprocess.check_output([opt.nm,"-n",str(opt.elf)],text=True).splitlines():
        match=re.match(r"^(\w+) [Tt] (.+)$",line)
        if match: symbols.append((int(match[1],16),match[2]))
    objects=[(0,"?")]
    if opt.map:
        for line in opt.map.read_text().splitlines():
            match=re.match(r"\s+\.text\S*\s+(0x\w+)\s+(0x\w+)\s+(\S+)",line)
            if match and int(match[2],16): objects.append((int(match[1],16),Path(match[3]).name))
        objects.sort()
    def owner(tab,pc):
        return tab[bisect.bisect_right(tab,(pc,"\uffff"))-1][1]
    counts=collections.Counter()
    report=collections.Counter()
    rejected=collections.Counter()
    words=0
    check(sn>0 and sh+ss*sn<=len(data),"missing section headers")
    for i in range(sn):
        _,typ,attr,addr,off,size=struct.unpack_from(">6I",data,sh+ss*i)
        if not attr&4 or typ==8: continue
        check(off+size<=len(data) and size%4==0,"malformed code section")
        words+=size//4
        for j,(word,) in enumerate(struct.iter_unpack(">I",data[off:off+size])):
            for group,op in decode(word):
                counts[group]+=1
                if opt.report and group != "II":
                    pc=addr+4*j
                    report[owner(objects,pc),owner(symbols,pc),group,op]+=1
                if not allowed(group,op):
                    pc=addr+4*j
                    rejected[owner(objects,pc),owner(symbols,pc),op]+=1
    check(words,"no code")
    if opt.report:
        with opt.report.open("w") as out:
            print("object","symbol","class","instruction","count",sep="\t",file=out)
            for key,n in sorted(report.items()):
                print(*key,n,sep="\t",file=out)
    print(opt.elf,hex(entry),hex(flags),words,"words",dict(counts))
    for (obj,sym,op),n in rejected.most_common():
        print(f"{obj}\t{sym}\t{op}\t{n}")
    check(opt.baseline or not rejected,"unsupported IP63 instructions")
if __name__=="__main__":
    main()

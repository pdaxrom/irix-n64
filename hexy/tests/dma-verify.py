"""Compare O32 socket checks, all RMII frames, IFG and the HXD1 counters."""
from pathlib import Path
import re
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tang"))
from rxprofiles import profiles

root = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
uart = (root / "uart.log").read_text()
rtl = (root / "rtl.log").read_text()


def check(ok, what):
    if not ok:
        raise SystemExit(f"RX DMA: {what}")


ido = "HX IDO START" in uart
bursts = "HX ONLY BURSTS" in uart
soak = "HX ONLY SOAK" in uart
names = [] if soak else ["short", "mtu", "sweep"]
if not ido and not soak:
    names += ["mixed", "steady"]
if not ido and not bursts:
    names.append("soak")
extra = ["IDO"] if ido else ([] if soak else ["576"])
for marker in [n.upper() for n in names] + extra + ["CHECK"]:
    check(f"HX {marker} PASS" in uart, marker)
check("HX FAIL" not in uart and re.search(r"PASS Tang RTL .*writes=0", rtl), "simulation")
expected = [(43, 64, 0, 1), (1472, 64, 0, 1)] + [(1472, 48, g, 0) for g in (300, 0)] * 6
if ido or soak:
    expected = []
for name in names:
    expected.extend((*case, 2 if name == "soak" and case[1] > 1 else 0)
                    for case in profiles[name])

gaps = [int(s.split()[1]) for s in (root/"rmii.log").read_text().splitlines()
        if s.startswith("GAP ")]
want_gaps = []
tx = rx = seen = 0
requests, replies, groups = [], [], []
payload = b""
remaining = 0
for line in (root/"packets.log").read_text().splitlines():
    direction, data = line.split()
    frame = bytes.fromhex(data)
    ether = frame[8:-4]
    check(frame[:8] == b"\x55"*7 + b"\xd5" and zlib.crc32(ether) ==
          int.from_bytes(frame[-4:], "little"), "preamble or FCS")
    tx += direction == "TX"
    rx += direction == "RX"
    if ether[12:14] != b"\x08\x00":
        continue
    if ether[23] == 1:
        check(len(ether) == 1514, "ICMP size")
        (requests if direction == "RX" else replies).append(ether[38:])
    if ether[23] != 17:
        continue
    port = 36 if direction == "TX" else 34
    if int.from_bytes(ether[port:port+2], "big") != 7005:
        continue
    p = ether[42:]
    if direction == "TX":
        check(not remaining, "overlapping groups")
        count, gap, mode = p[1], int.from_bytes(p[2:4], "big"), p[4]
        groups.append((len(p), count, gap, mode))
        payload = p[1:]
        remaining = count
        ticks = max(48, 50*gap - 4*len(frame))
        for i in range(1, count):
            if mode == 2 and i == count//2:
                want_gaps.extend([ticks-1526*4-48, 48])
            else:
                want_gaps.append(ticks)
    else:
        check(remaining and p[0] == count-remaining and p[1:] == payload, "order or payload")
        remaining -= 1
        seen += 1

check(not remaining and expected == groups and gaps == want_gaps, "profiles or IFG")
check(len(requests) == (60 if "soak" in names else 0) and requests == replies, "ICMP replies")
check(f"HX RING active=1 accepted={rx} missed=0 desc=0 space=0 bad=0 filtered=0" in uart,
      "MAC counters")
check(f"pub={rx} done={rx} peak=" in uart and "cancel=0 faults=0" in uart, "DMA accounting")
if not ido and not soak:
    check("peak=64" in uart, "no full DDR ring")
check(f" RX {rx} TX {tx} drop 0 " in uart, "socket run counters")
print(f"PASS {len(groups)} groups UDP={seen} ICMP={len(requests)} IDO={ido} RX={rx} TX={tx}")

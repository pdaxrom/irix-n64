"""Reconcile the test peer, HXR1, the driver and IRIX netstat UDP counters."""
from pathlib import Path
import os
import re
import sys
import zlib

root = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
uart = (root / "uart.log").read_text()
rtl = (root / "rtl.log").read_text()
events = (root / "events.log").read_text()
periods = (12000, 9000, 7500) if "HX TRAIN us=12000 " in uart else (6000, 3000, 2000, 1000, 500, 0)


def check(ok, what):
    if not ok:
        raise SystemExit(f"RX stream: {what}")


check("HX STREAM PASS" in uart and "HX CHECK PASS" in uart and
      re.search(r"PASS Tang RTL .*writes=0", rtl), "guest completion")
gaps = [int(s.split()[1]) for s in (root / "rmii.log").read_text().splitlines()
        if s.startswith("GAP ")]
check(gaps == [max(48, us*50-1526*4) for us in periods for _ in range(191)], "IFG")
groups, rx, tx, remaining = [], 0, 0, 0
sample = []
for line in (root / "packets.log").read_text().splitlines():
    direction, h = line.split()
    wire = bytes.fromhex(h)
    frame = wire[8:-4]
    check(wire[:8] == b"\x55"*7 + b"\xd5" and
          zlib.crc32(frame) == int.from_bytes(wire[-4:], "little"), "FCS")
    rx += direction == "RX"
    tx += direction == "TX"
    if frame[12:14] != b"\x08\x00" or frame[23] != 17:
        continue
    port = 36 if direction == "TX" else 34
    if int.from_bytes(frame[port:port+2], "big") != 7005:
        continue
    p = frame[42:]
    check(len(p) == 1472, "MTU")
    if direction == "TX":
        check(not remaining and p[1] == 192, "train size")
        groups.append(int.from_bytes(p[2:4], "big"))
        remaining, data = 192, p[1:]
    else:
        check(remaining and p[0] == 192-remaining and p[1:] == data, "sequence")
        sample.append(rx-1)
        remaining -= 1
check(tuple(groups) == periods and not remaining, "incomplete train")

rows = re.findall(r"HX TRAIN us=(\d+) got=(\d+)/192 accepted=(\d+) missed=(\d+) "
                  r"desc=(\d+) elapsed=(\d+)\s+HX UDP in=(\d+) fullsock=(\d+)", uart)
check(len(rows) == len(periods), "sysmp UDP statistics")
missed = queued = 0
print("period_us got missed driver_drop fullsock elapsed_us Mbit/s")
for expected, row in zip(periods, rows):
    us, got, accepted, refused, desc, elapsed, udp, full = map(int, row)
    check(us == expected and accepted+refused == 192 and desc == 0, "hardware drops")
    check(accepted >= udp and got+full == udp and elapsed > 0, "socket drops")
    missed += refused
    queued += accepted-udp
    print(us, got, refused, accepted-udp, full, elapsed, f"{got*1472*8/elapsed:.3f}")
check(f"accepted={rx-missed} missed={missed} desc=0 space={missed} bad=0 filtered=0" in uart,
      "HXR1 totals")
check(f"qfull={queued} nomem=0 len=0" in uart, "queue accounting")
check(f" RX {rx-missed-queued} TX {tx} drop {missed+queued} " in uart, "driver totals")
if "HX DDR " in uart:
    check(f"pub={rx-missed} done={rx-missed} " in uart and
          "cancel=0 faults=0" in uart and not queued, "DDR completion")
else:
    check("HX PIO irqmax=" in uart and "RX_BL8=0 " in events, "PIO mode")
if "[rxstage " in events or os.getenv("HX_RX_LATENCY") == "1":
    # Ordinal matching is valid only for a complete stream. ARP and the
    # startup UDP exchange must also reach ether_input in the correct order.
    check(not missed and not queued and len(sample) == 192*len(groups), "latency sample")
    stages = [[] for _ in range(5)]
    for stage, n, t in re.findall(r"\[rxstage (\d+) (\d+) (\d+)\]", events):
        col = stages[int(stage)]
        check(int(n) == len(col)+1, "nonconsecutive stage")
        col.append(int(t))
    stack = [int(t) for t in re.findall(r"\[rxstack (\d+)\]", events)]
    dma = "HX DDR " in uart
    if not dma:
        check(not stages[3] and not stages[4], "unexpected DMA")
        stages = stages[:3]
    stages.append(stack)
    check(all(len(col) == rx for col in stages), "missing stage or ether_input")
    check(all(list(row) == sorted(row) for row in zip(*stages)), "stage order")
    names = ["HXR1", "ACK"] + (["DDR", "return"] if dma else []) + ["ether_input"]
    print("from last FCS dibit, SYS cycles: median (lower), p99, max")
    for name, col in zip(names, stages[1:]):
        data = sorted(col[i]-stages[0][i] for i in sample)
        print(name, data[(len(data)-1)//2], data[(99*len(data)-1)//100], data[-1])
    print(f"PASS latency samples={len(sample)} ether_input={len(stack)}")
print(f"PASS RX={rx} TX={tx} missed={missed} queue={queued}")

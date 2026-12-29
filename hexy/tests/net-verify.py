"""Verify the RX fault run against the actual RMII and MDIO traces."""
from pathlib import Path
import re
import sys
import zlib


def check(ok, name):
    if not ok:
        raise SystemExit("te0: " + name)


root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(".")
uart = (root / "uart.log").read_text()
trace = (root / "rmii.log").read_text().splitlines()
check("HX CHECK PASS" in uart and "HX FAIL" not in uart, "guest test")
check("HX PACE filtered 16 full 0" in uart and "HX PACE UDP 16 PASS" in uart, "paced RX")
check("HX POLL received 1 irq 0" in uart, "IRQ suppressed during watchdog test")
check("HX PHY RECOVERY PASS" in uart and "HX ERRORS PASS" in uart, "recovery")
check(re.search(r"HX RX poll=[1-9]\d* restart=1 resync=0 q=0 peak=\d+ qfull=0 nomem=0 len=0", uart),
      "queue, allocation or watchdog counters")
check("HX RX ORDER PASS" in uart and " speed 0 " in uart, "wrap and link down")
check(re.search(r"PASS Tang RTL .*writes=0", (root / "rtl.log").read_text()), "RTL completion or SD writing")

# MMD 7.60 bit 1 is initially set in the test PHY. Require its readback
# before autonegotiation and one more restart on explicit down/up.
an = [i for i, line in enumerate(trace) if line == "MDIO W 0 4608"]
check(len(an) == 2, "expected initial negotiation and a single explicit restart")
check(trace.index("MDIO R 14 2") < trace.index("MDIO W 14 0") < trace.index("MDIO R 14 0") < an[0],
      "EEE advertisement was not cleared and verified")
check(an[0] < trace.index("PHY silent RX") < trace.index("PHY renegotiation") < an[1],
      "missing silent-RX fault or restart")

tx = bad = rx = 0
ordered, bursts = [], []
ring = "HX RING active=1" in uart
if len(sys.argv) > 2:
    check(sys.argv[2] == ("ring" if ring else "legacy"), "unexpected MAC mode")
if ring:
    check("HX BURST UDP 80 PASS" in uart, "minimum IFG UDP")
    check(re.search(r"HX RX ORDER PASS [1-9]\d*", uart), "no descriptor wrap in ordering test")
else:
    check("HX RING active=0" in uart, "legacy capability")
for line in (root / "packets.log").read_text().splitlines():
    direction, raw = line.split()
    frame = bytes.fromhex(raw)
    check(frame[:8] == b"\x55"*7 + b"\xd5" and 72 <= len(frame) <= 1526, "wire frame")
    data = frame[8:-4]
    if zlib.crc32(data) != int.from_bytes(frame[-4:], "little"):
        check(direction == "RX", "bad TX checksum")
        bad += 1
    if direction == "TX":
        tx += 1
        check(data[6:12].hex() == "02504d415863", "source address")
    else:
        rx += 1
        if data[12:14] == b"\x08\x00" and data[23] == 17 and int.from_bytes(data[34:36], "big") == 7002:
            ordered.append(data[42])
        if data[12:14] == b"\x08\x00" and data[23] == 17 and int.from_bytes(data[34:36], "big") == 7003:
            bursts.append(data[42])
check(bursts == list(range(16)) * (5 if ring else 0), "unexpected minimum IFG series")
check(ordered == list(range(16)), "fixture did not send exactly one ordered UDP batch")
check(bad == 1, "expected one injected bad FCS")
out, hw = map(int, re.search(r"HX TX counts (\d+) (\d+)", uart).groups())
check(out == hw == 4, "first ARP/UDP exchange counted incorrectly")
final = re.findall(r"HX IRQ .* RX (\d+) TX (\d+) drop (\d+) speed (\d+)", uart)[-1]
if len(sys.argv) > 3:
    check(final[3] == sys.argv[3], "unexpected negotiated speed")
check(tx == int(final[1]) == sum(x.startswith("TX ") for x in trace), "TX trace disagrees with driver")
check({x.split()[2] for x in trace if x.startswith("TX ")} == {final[3]}, "link speed")
if ring:
    # A 16-frame burst has 15 interpacket gaps. Count RMII rising edges,
    # including all ten repetitions of each symbol at the lower link rate.
    gaps = [int(line.split()[1]) for line in trace if line.startswith("GAP ")]
    check(gaps == [48 if final[3] == "100" else 480] * 75, "RMII burst spacing")
    totals = re.findall(r"HX RING active=1 accepted=(\d+) missed=(\d+) desc=(\d+) space=(\d+) bad=(\d+) filtered=(\d+) peak=(\d+) age256=(\d+) ready=(\d+)", uart)
    published, missed, desc, space, invalid, filtered, peak, age, pending = map(int, totals[-1])
    check(published == int(final[0]) and filtered == 24 and invalid == bad, "MAC counters")
    check(rx == published + filtered + invalid and not (missed or desc or space or pending), "RX accounting")
    dma = re.findall(r"HX DDR status=([0-9a-f]+) pub=(\d+) done=(\d+) peak=(\d+) stalls=(\d+) cancel=(\d+) faults=(\d+)", uart)
    if dma:
        status, pub, done, depth, stalls, cancel, faults = dma[-1]
        check(int(status, 16) & 0x600000 == 0x400000 and int(pub) == int(done) == published, "DMA publication")
        check(1 <= int(depth) <= 64 and int(cancel) == int(faults) == 0, "DMA ownership")
        check(1 <= peak <= 32 and age, "staging FIFO")
    else:
        check(4 <= peak <= 32 and age, "queue measurements")
    if "RX DMA 64 x 2048" in uart:
        check(dma, "no DMA statistics")
    check(int(final[2]) == filtered + invalid, "software loss accounting")
    check(re.search(r"HX POOL ready=16 empty=\d+ txq=0 peak=\d+ full=0 cancel=0", uart), "RX pool or TX queue")
print(f"PASS te0 {final[3]} Mb/s, RMII TX={tx} RX={rx}, bad FCS={bad}, paced UDP 16/16, burst {len(bursts)}")

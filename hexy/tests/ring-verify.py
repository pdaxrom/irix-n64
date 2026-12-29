"""Cross-check RX saturation, queued TX and peripheral stress against the PHY trace."""
from pathlib import Path
import re
import sys
import zlib


def check(ok, reason):
    if not ok:
        raise SystemExit("te0 ring: " + reason)


root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(".")
uart = (root / "uart.log").read_text()
rtl = (root / "rtl.log").read_text()
for marker in ("HX GROUP PASS", "HX TX QUEUE PASS", "HX RING RECOVERY PASS", "HX MIX PASS", "HX CHECK PASS"):
    check(marker in uart, marker)
check("HX FAIL" not in uart and "PANIC:" not in uart and re.search(r"PASS Tang RTL .*writes=0", rtl),
      "unexpected guest fault or SD write")
queued, tight, overload = [], [], []
tx = rx = 0
for line in (root / "packets.log").read_text().splitlines():
    direction, raw = line.split()
    frame = bytes.fromhex(raw)
    data = frame[8:-4]
    check(frame[:8] == b"\x55"*7 + b"\xd5" and 60 <= len(data) <= 1514, "frame length")
    check(zlib.crc32(data) == int.from_bytes(frame[-4:], "little"), "FCS mismatch")
    ip = data[12:14] == b"\x08\x00" and data[23] == 17
    if direction == "TX":
        tx += 1
        if ip and int.from_bytes(data[36:38], "big") == 7004:
            queued.append(data[42:])
    else:
        rx += 1
        if ip and int.from_bytes(data[34:36], "big") == 7003:
            tight.append(data[42])
        if data[:6] == b"\xff"*6 and data[12:14] == b"\x88\xb5":
            overload.append(data[14])
check(queued == [bytes([i])*128 for i in range(17,25)], "queued payload, order or duplicate")
dma = "HX DMA SATURATE" in uart
count = 106 if dma else 40
check(overload == list(range(count)), "unexpected saturation sequence")
check(tight == list(range(16))*5, "mixed-load UDP sequences")
check("HX POOL ready=16 empty=" in uart and "txq=0 peak=7 full=0 cancel=0" in uart, "TX not drained")
stats = re.findall(r"HX IRQ .* RX (\d+) TX (\d+) drop (\d+) speed (\d+) under (\d+/\d+) bad (\d+/\d+) lost (\d+/\d+)", uart)[-1]
published, transmitted, drops, speed = map(int, stats[:4])
check(transmitted == tx and published + drops == rx and drops in ((9, 10) if dma else (9,)), "MAC versus guest counters")
check(f"HX RING active=1 accepted={published} missed={drops-1} desc={drops-1} space=0 bad=0 filtered=1 peak=32" in uart,
      "exact overrun and filter counters")
check(stats[4:] == ("0/0",)*3 and "qfull=0 nomem=0 len=0" in uart, "queue or device errors")
if "HX IDO START" in uart:
    check(dma and re.search(r"HX IDO START.*HX MIX START.*HX MIX END.*HX MIX PASS.*HX IDO PASS",
                            uart, re.S), "compiler or concurrent load")
    interval = rtl.split("HX MIX START", 1)[1].split("HX MIX END", 1)[0]
    reads = [int(n) for n in re.findall(r"\[sim\] \d+ cycles; SD reads=(\d+)", interval)]
    check(len(reads) >= 2 and reads[-1] > reads[0], "no EFS traffic during mix")
    events = (root / "events.log").read_text()
    check("[reserved unchanged 1]" in events and "outside 0]" in events, "DMA memory bounds")
    loops, pcm, keys, mice = map(int, re.search(
        r"HX MIX PASS (\d+) loops (\d+) PCM bytes (\d+) keys (\d+) mice", uart).groups())
    check(f"[mixed events {mice}]" in events and keys == 2*mice and mice > 0, "PS/2 delivery")
    check(loops >= 5 and pcm > 32768 and re.search(r" U8 [1-9]\d* S16 0 DAC [1-9]", events),
          "audio or traffic generator")
    check(f"pub={published} done={published} " in uart and "cancel=0 faults=0" in uart,
          "DDR ownership")
    print(f"PASS IDO, overlapping reads>={reads[-1]-reads[0]}, keys={keys} mice={mice} loops={loops}")
print(f"PASS {speed} Mb/s saturation {count-drops+1}+{drops-1}, TX order 8/8, mixed UDP 80/80, RMII RX={rx} TX={tx}")

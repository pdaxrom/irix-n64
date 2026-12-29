"""Check device traces independently from the O32 process. Run in the mode directory."""
import hashlib
import os
from pathlib import Path
import re
import sys
import zlib


def require(ok, detail):
    if not ok:
        raise SystemExit("IP63 verification failed: " + detail)


def numbers(pattern, log):
    match = re.search(pattern, log, re.M)
    require(match, "missing " + pattern)
    return tuple(map(int, match.groups()))


def decode_screen(path):
    # Match the actual post-composition RGB frame against the firmware font.
    header = Path(os.environ["PMAX"], "bios/font.h").read_text()
    glyphs = {tuple(map(int, row.split(","))): chr(32+i)
              for i, row in enumerate(re.findall(r"\{([\d,]+)\}", header))}
    require(len(glyphs) >= 94, "font table")
    magic, size, vmax, pixels = Path(path).read_bytes().split(b"\n", 3)
    require((magic, size, vmax, len(pixels)) == (b"P6", b"640 480", b"255", 921600), path)
    rows = []
    for y in range(30):
        row = ""
        for x in range(80):
            pattern = []
            for j in range(16):
                start = 3 * ((y*16+j)*640+x*8)
                pattern.append(sum((pixels[start+k*3] > 127) << (7-k) for k in range(8)))
            row += glyphs.get(tuple(pattern), "~")
        rows.append(row.rstrip())
    return "\n".join(rows)


def output(command):
    lines = uart.split("# " + command + "\n")
    require(len(lines) > 1, "missing command " + command)
    return lines[1].split("\n# ")[0].strip()


def check_pcm():
    samples = [tuple(map(int, line.split())) for line in Path("pcm.log").read_text().splitlines()]
    require(len(samples) == 912, "number of valid PCM strobes")
    pos = 0
    for n, period, left, right, high in [(512, 12000, 8192, 57344, 65280-32768),
                                         (256, 2000, 4660, 56507, 32767),
                                         (16, 2000, 4660, 56507, 32767),
                                         (128, 2000, 4660, 56507, 32767)]:
        for i in range(n):
            t, l, r = samples[pos+i]
            ref = (32768, high) if i == 0 else (0, 0) if i == 1 else (left, right)
            require((l, r) == ref, f"PCM frame {pos+i}: {(l,r)} != {ref}")
            require(t == samples[pos][0] + i*period, f"PCM period at {pos+i}")
        pos += n


mode = sys.argv[1]
require(mode in ("bare", "local", "key100", "mixed"), "unknown configuration")
has_keyboard = mode != "bare"
has_mouse = mode in ("local", "mixed")
uart = Path("uart.log").read_bytes().replace(b"\r", b"").decode("latin1")
rtl = Path("rtl.log").read_text(errors="replace")
events = Path("events.log").read_text(errors="replace")
Path("uart.txt").write_text(uart)
require(hashlib.sha256(Path("card.img").read_bytes()).hexdigest()
        == Path("card.before").read_text().split()[0], "SD image changed")
cycles, reads = numbers(r"^PASS Tang RTL (\d+) cycles, SD reads=(\d+) writes=0$", rtl)
require(reads > 0 and "DEBUG preload" not in events, "ROM path or SD reads")
for message in ("HexyCore ROM 0001", "SD STAGE1 p1 HEXYBE.BIN", "HexyCore GO sd0p2:/unix",
                "IP63 HexyCore O32 BE", "IP63 EARLY PASS", "IRIX Release 6.5-IP63_O32 IP63",
                "IP63 sd0p2 32768 sectors read-only", "EFS root mounted read-only",
                "IRIX PID 1", "INIT: SINGLE USER MODE", "Entering Single User Mode",
                "HX EROFS RAM PASS", "HX CHECK PASS", "HX-" + mode.upper() + "-OK"):
    require(message in uart, message)
for bad in ("HX FAIL", "PANIC:", "panic:", "FAULT vector", "Unknown type", "unknown class",
            "IP63 O32 FAIL", "Segmentation fault", "Bus error", "not found", "R4000"):
    require(bad not in uart, bad)
require(output("uname -m") == "IP63", "machine name")
ranges = [(int(a, 16), int(s, 16)) for a, s in re.findall(r"HX DMA ([0-9a-f]+) ([0-9a-f]+)", uart)]
require([s for a, s in ranges] == [307200, 614400, 614400, 32768], "DMA regions")
for i, (a, s) in enumerate(ranges):
    require(131072 <= a and a+s <= 0x7f80000 and a % (32768 if i == 3 else 4096) == 0,
            f"DMA alignment and bounds {a:x}")
    for b, n in ranges[:i]:
        require(a+s <= b or b+n <= a, "DMA overlap")
text, fb0, fb1, pcm, outside = numbers(r"\[DMA bytes (\d+) (\d+) (\d+) (\d+) outside (\d+)\]", events)
require(text and not outside, "scanout or DMA outside allocated buffers")
require("[reserved unchanged 1]" in events, "boot arguments or upper 512 KiB changed")
frames, lit, kb, mouse, dma, blit, *irqs = numbers(
    r"\[RTL frames (\d+) nonblack (\d+) PS2 (\d+)/(\d+) DMA (\d+) blit (\d+) IRQ" + r" (\d+)"*6 + r"\]", events)
require(frames > 0 and lit > 0 and dma and blit and Path("bios.ppm").is_file(), "BIOS or text")
mdio, arp, icmp, udp = numbers(r"\[PHY mdio (\d+) arp (\d+) icmp (\d+) udp (\d+)\]", events)
require(mdio > 0, "PHY identification")
inv = re.findall(r"^INV (\d+ \d+ \d+ \d+ [0-9a-f]+)$", uart, re.M)
expected = {"4 161 0 1 1c200", "2 163 2 0 100000", "13 162 0 0 0", "11 160 96 0 80",
            "14 165 0 0 2", "8 0 167 0 1cc816", "3 1 0 0 8000000", "3 9 0 0 80",
            "3 4 0 0 2000", "3 3 0 0 2000", "1 2 0 0 400", "1 3 0 0 210",
            "7 164 0 0 50", "10 166 0 0 10"}
if has_keyboard:
    expected.add("14 1 0 0 1")
if has_mouse:
    expected.add("14 1 0 0 0")
require(set(inv) == expected and len(inv) == len(expected), "inventory " + repr(expected ^ set(inv)))
require(f"HX INVENT PASS {len(inv)}" in uart, "SGI_INV_READ vs getinvent")
Path("inventory.txt").write_text("\n".join(inv) + "\n")
summary = output("hinv" if mode == "bare" else "hinv -v")
for label in ("HexyCore MIPS II BE", "FPU 0: COP1", "HexyCore IP63 board: 96 MHz",
              "Main memory size: 128 Mbytes", "Instruction cache size: 8 Kbytes", "Data cache size: 8 Kbytes",
              "HexyCore UART", "Integral SD SPI", "SD disk sd0", "Dual PS/2 controller",
              "Graphics board: HexyCore fb0", "Audio: HexyCore stereo PCM DMA", "Integral Ethernet: te0"):
    require(summary.count(label) == 1, "hinv " + label)
for item, present in (("Keyboard", has_keyboard), ("Mouse", has_mouse)):
    require(summary.count("PS/2 " + item) == int(present), item)
if mode == "bare":
    require(not (kb or mouse or arp or icmp or udp) and irqs[0], "UART only, link absent")
    for marker in ("IP63-LOGIN-OK", "IP63-SHELL-OK", "IP63-test", "is:s:initdefault:", "te0=0", "te1=1"):
        require(marker in uart.splitlines(), marker)
    for switch, label in (("-t cpu", "CPU 0"), ("-t fpu", "FPU 0"), ("-c memory","Main memory"),
                          ("-c disk","SD disk"), ("-c serial","UART"), ("-c misc","Dual PS/2")):
        require(label in output("hinv " + switch), switch)
    for unit in (0,1):
        require(f"# hinv -s -d te -u {unit}\n# echo te{unit}=$?\nte{unit}={unit}" in uart,
                "silent unit selection")
    programs = sorted(line.split()[-1] for line in output("ls -l /sbin").splitlines() if line.startswith("-"))
    require(programs == Path("manifest").read_text().splitlines(), "/sbin manifest")
else:
    speed = 10 if mode == "local" else 100
    if mode == "key100":
        require(kb and not mouse and irqs[2] and irqs[4] and not irqs[0] and not irqs[3],
                "PS/2 keyboard and Ethernet only")
    else:
        require(kb and mouse and all(irqs[1:5]) and fb1 and pcm, "IP3-IP6 and client DMA")
    require(arp and icmp and udp and f"speed {speed} " in uart, "RMII traffic")
    require("192.0.2.1" in output("ifconfig te0") and "192.0.2.2" in uart, "interface address")
    require(re.search(r"1 packets transmitted, 1 packets received, 0(\.0+)?% packet loss", uart), "ICMP")
    rates = re.findall(r"^TX \d+ (\d+) ", Path("rmii.log").read_text(), re.M)
    require(set(rates) == {str(speed)}, "RMII clock")
    damaged = 0
    tx_sizes = []
    for record in Path("packets.log").read_text().splitlines():
        direction, data = record.split()
        frame = bytes.fromhex(data)
        require(frame[:8] == b"\x55"*7 + b"\xd5", "RMII preamble and SFD")
        if direction == "TX":
            tx_sizes.append(len(frame)-12)
            require(frame[14:20].hex() == "02504d415863", "source MAC")
        if zlib.crc32(frame[8:-4]) != int.from_bytes(frame[-4:], "little"):
            require(direction == "RX", "TX FCS")
            damaged += 1
    require(damaged == int(mode == "local"), "intentional FCS injection")
    require(len(rates) == len(tx_sizes), "RMII trace and packet count")
    for label in ("Root sd0p2, EFS read-only", "RGB666, Blitter DMA, cursor 32x32",
                  "RTL8201F", "MAC 02:50:4d:41:58:63", "U8/S16LE"):
        require(label in summary, label)
    screen = decode_screen("hinv.ppm")
    Path("screen.txt").write_text(screen + "\n")
    for label in ("# ", "HexyCore IP63 board", "HexyCore MIPS II BE", "PS/2 Keyboard", "PCM DMA", "te0"):
        require(label in screen, "missing on RGB output: " + label)
    require(("PS/2 Mouse" in screen) == has_mouse, "mouse on RGB output")
    rgb, u8, s16, dac = numbers(r"\[CHECK pixels (\d+) U8 (\d+) S16 (\d+) DAC (\d+)\]", events)
    if mode != "key100":
        require(dac > 0, "PT8211 stream")
    if mode == "key100":
        require("PS/2 Mouse" not in uart and "PS/2 Keyboard" in output("hinv -c misc"),
                "keyboard without mouse")
        for switch, label in (("-c processor", "CPU 0"), ("-c processor", "FPU 0"),
                              ("-c bus", "Integral SD SPI"), ("-c iobd", "HexyCore IP63 board"),
                              ("-t ethernet", "te0"), ("-c network", "te0")):
            require(label in output("hinv " + switch), switch)
        for marker in ("HX-INT-OK", "HX-EOF-OK", "HX NET PASS"):
            require(marker in uart.splitlines(), marker)
        require(udp == 2 and 1514 in tx_sizes and 79 in tx_sizes, "UDP at 100 Mbps")
        require("speed 0 " in output("hxcheck stat"), "interface down")
    elif mode == "local":
        require(fb0 and rgb == 248, "palette, RGB565, clipping and mouse reference frames")
        require("HX VIDEO PASS" in decode_screen("restored.ppm"), "return to text mode")
        require(tx_sizes.count(1514) >= 2 and 79 in tx_sizes, "maximal and unaligned UDP")
        check_pcm()
        host_bytes = re.findall(r"\[PS2 1 host (\w+)\]", events)
        require("ed 4 ed 0" in " ".join(host_bytes), "Caps Lock LED command and ACK")
        for marker in ("HX-INT-OK", "HX-EOF-OK", "release=0", "HX INPUT PASS", "HX VIDEO PASS", "HX AUDIO PASS",
                       "HX ERRORS PASS", "te0=0"):
            require(marker in uart.splitlines(), marker)
        for switch, label in (("-v -c graphics","Blitter"), ("-v -c audio","PCM DMA"),
                              ("-c network","te0"), ("-d te -u 0","te0"), ("-c misc","PS/2 Mouse")):
            require(label in output("hinv " + switch), switch)
        require(uart.count("HX NET PASS") == 2 and udp >= 6, "UDP / down / up")
        bad, full, foreign = numbers(r"HX RX bad FCS (\d+) full (\d+) foreign (\d+)", uart)
        require(bad and foreign and (full or foreign == 8), "RX errors or all eight filtered")
        require(numbers(r"HX RX ORDER PASS (\d+)",uart)[0] > 0, "RX ordering across wrap")
    else:
        duration, = numbers(r"\[mixed cycles (\d+)\]", events)
        injections, = numbers(r"\[mixed events (\d+)\]", events)
        loops, count, keys, mice = numbers(r"HX MIX PASS (\d+) loops (\d+) PCM bytes (\d+) keys (\d+) mice", uart)
        require(duration >= 92*96000000 and "[Count wrap cycle " in rtl, "Count rollover / duration")
        require(loops == udp and count > 131072 and u8 > 92*8000 and min(keys,mice) > 300, "mixed load")
        require(injections == mice and keys == mice*2, "lost or duplicated events")
        require(uart.count("HexyCore IP63 board") == 2 and irqs[0], "repeated inventory and UART")
        require("# uname -m\nIP63\n" in uart.split("HX MIX PASS")[-1], "live shell after load")
print(f"PASS IP63 {mode} cycles={cycles} reads={reads} writes=0 inventory={len(inv)} "
      f"frames={frames} DMA={dma} blit={blit} IRQ={irqs} ARP={arp} ICMP={icmp} UDP={udp}")

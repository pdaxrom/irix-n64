"""Send one IP63 EFS to a single rescue console on an isolated LAN."""
import argparse
import ipaddress
import os
from pathlib import Path
import secrets
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import time

BLOCK = 16384
GROUP = 32
PORT = 6363
ZERO = bytes(BLOCK)


def block_map(image):
    info = os.fstat(image.fileno())
    if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= 2**31 or info.st_size % (64*1024):
        raise ValueError("expected regular EFS, multiple of 64 KiB, at most 2 GiB")
    image.seek(0)
    result = bytearray()
    for _ in range(info.st_size // BLOCK):
        block = image.read(BLOCK)
        if len(block) != BLOCK:
            raise ValueError("short image")
        result.append(block != ZERO)
    if not result[0]:
        raise ValueError("missing EFS superblock")
    return bytes(result)


def progress(sent, total, done, size, changed, rates):
    def bar(label, current, end):
        n = current*12//end
        pc = (current*1000//end)/10
        return f"{label} [{'#'*n}{'-'*(12-n)}] {pc:5.1f}%"
    tty = sys.stdout.isatty()
    if tty or done == size or done <= GROUP*3 or done % 512 == 0:
        print(bar("NET", sent, total), bar("SD", done, size),
              f"diff {changed*BLOCK//1024:7d} KiB",
              "KiB/s net/read/write/verify", "/".join(str(x) if x else "-" for x in rates),
              end="\r" if tty and done != size else "\n", flush=True)


def dashboard(path, sent, total, done, size, changed, rates, elapsed):
    """Publish only acknowledged progress. The browser needs no HTTP server."""
    def bar(label, n, limit, color):
        return (f'<label>{label}<b>{(10000*n//limit)/100:.2f}%</b>'
                f'<progress style="accent-color:{color}" value="{n}" max="{limit}"></progress>'
                f'<small>{n*BLOCK/2**20:.2f} of {limit*BLOCK/2**20:.2f} MiB</small></label>')

    refresh = '<meta http-equiv="refresh" content="4">' if done < size else ''
    labels = ('Network', 'SD read', 'SD write', 'SD verification')
    speeds = ''.join(f'<div>{rate or "—"}<small>{label}</small></div>'
                     for label, rate in zip(labels, rates))
    average = done*BLOCK/1024/elapsed if elapsed else 0
    page = f"""<!doctype html><html lang="en"><meta charset="utf-8">{refresh}
<title>HexyCore · IRIX · {(1000*done//size)/10:.1f}%</title>
<style>
body{{max-width:38em;margin:8vh auto;padding:1em;background:#101820;color:#f3f5f6;
font:18px system-ui,sans-serif;font-variant-numeric:tabular-nums}}
b{{float:right}}label,small,progress{{display:block}}label{{margin:2em 0}}
progress{{width:100%;height:1.3em;margin:.5em 0}}small{{color:#abc2cf}}
section{{display:flex;flex-wrap:wrap;justify-content:space-between;gap:1em}}
</style><h1>HexyCore · IRIX 6.5</h1>
{bar("Received over Ethernet",sent,total,"#61c4ff")}
{bar("Verified on SD card",done,size,"#5cdbb7")}
<section>{speeds}</section>
<p>Differing blocks total {changed*BLOCK/2**20:.2f} MiB</p>
<small>Rates for the last batch are in KiB/s. A dash marks a skipped step.
<br>Verified at {average:.1f} KiB/s on average · Updated at {time.strftime('%H:%M:%S')}</small></html>"""
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(page.encode("utf-8"))
    os.replace(tmp.name, path)


def stream(image, present, conn, token, report=progress, initial=None):
    """No disk offsets over the wire. The client always checks its own geometry."""
    count = len(present)
    total = sum(present)
    sent = 0
    initial = initial or os.fstat(image.fileno())
    with conn.makefile("rb") as reader:
        if not secrets.compare_digest(reader.read(32), token.encode("ascii")):
            raise ValueError("incorrect session token")
        conn.settimeout(180)
        conn.sendall(struct.pack(">II", 0x45465332, count) + present)
        for begin in range(0, count, GROUP):
            end = min(begin+GROUP, count)
            data = bytearray()
            for i in range(begin+1, end+1):
                pos = i % count  # superblock last
                if present[pos]:
                    image.seek(pos * BLOCK)
                    block = image.read(BLOCK)
                    if len(block) != BLOCK:
                        raise ValueError("short image")
                    data.extend(block)
                    sent += 1
            current = os.fstat(image.fileno())
            if current.st_mtime_ns != initial.st_mtime_ns or current.st_size != initial.st_size:
                raise ValueError("source image modified during transfer")
            if data:
                conn.sendall(data)
            reply = reader.read(28)
            if len(reply) != 28:
                raise ValueError(f"lost SD acknowledgement after {begin} blocks")
            done, received, changed, *rates = struct.unpack(">7I", reply)
            if (done, received) != (end, sent) or changed > done:
                raise ValueError("invalid SD progress")
            report(sent, total, done, count, changed, rates)
    return sent*BLOCK


def address(value):
    ip = ipaddress.IPv4Address(value)
    if ip.is_unspecified or ip.is_multicast or ip.is_reserved:
        raise argparse.ArgumentTypeError("use a specific unicast IPv4 address")
    return str(ip)


def main(report=progress, token=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--bind", required=True, type=address, help="host IPv4 address")
    parser.add_argument("--peer", required=True, type=address, help="HexyCore IPv4 address")
    parser.add_argument("--html", action="store_true", help="also update out/ip63/rescue/progress.html")
    args = parser.parse_args()
    with args.image.open("rb") as image:
        initial = os.fstat(image.fileno())
        present = block_map(image)
        size = len(present) * BLOCK
        image.seek(512)
        sb = image.read(512)
        if not 0 < struct.unpack_from(">I", sb)[0] <= size // 512:
            raise ValueError("invalid EFS size")
        # efscat checks the superblock, checksum, clean flag and extent bounds.
        kernel = subprocess.check_output(["out/macos-efs/efscat", args.image, "/unix"])
        if not kernel.startswith(b"\x7fELF\x01\x02\x01") or b"IP63 HexyCore" not in kernel:
            raise ValueError("expected a big-endian IP63 /unix")
        if not os.path.samestat(initial, args.image.stat()):
            raise ValueError("source image replaced during validation")
        if args.html:
            path = Path("out/ip63/rescue/progress.html")
            path.parent.mkdir(parents=True, exist_ok=True)
            dashboard(path, 0, sum(present), 0, len(present), 0, [0]*4, 0)
            print(f"Progress: {path.resolve().as_uri()}", flush=True)

        def update(*values):
            report(*values)
            if args.html:
                try:
                    dashboard(path, *values, time.monotonic()-started)
                except OSError as exc:
                    print(f"Disabling HTML progress: {exc}", file=sys.stderr)
                    args.html = False

        token = token or secrets.token_hex(16)
        with socket.socket() as server:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind((args.bind, PORT))
            server.listen(1)
            print(f"Ready for {args.peer}, {size//512} sectors", flush=True)
            print(f"Server and one-time token: {args.bind} {token}", flush=True)
            while True:
                conn, peer = server.accept()
                with conn:
                    if peer[0] != args.peer:
                        continue
                    conn.settimeout(30)
                    started = time.monotonic()
                    sent = stream(image, present, conn, token, update, initial)
                    print(f"Sent {sent} bytes. Check the result on the rescue console.")
                    return


if __name__ == "__main__":
    main()

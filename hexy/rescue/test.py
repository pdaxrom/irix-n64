"""Exercise both ends on a Unix socket pair without any real storage access."""
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
from serve import BLOCK, block_map, dashboard, stream


def run(mode, changed=False, fault=None):
    with tempfile.TemporaryFile() as image:
        for i in range(36):
            image.write(bytes([0 if i==1 else i+1])*BLOCK)
        image.flush()
        present = block_map(image)
        token = "a"*32
        host, target = socket.socketpair()
        env = dict(os.environ, RESCUE_FD=str(target.fileno()))
        if changed:
            env["DIFFERENT"] = "yes"
        with host, target, subprocess.Popen(
            [sys.argv[1], mode, "sd0p20", "127.0.0.1", token], env=env,
            pass_fds=(target.fileno(),), stdout=subprocess.PIPE, stderr=subprocess.STDOUT
        ) as client:
            target.close()
            host.settimeout(5)
            if fault:
                assert host.recv(32) == token.encode()
                size = 20 if fault=="size" else len(present)
                host.sendall(struct.pack(">II",0x45465332,size))
                if fault=="map":
                    host.sendall(bytes([2])*size)
                elif fault=="short":
                    host.sendall(present+bytes(17))
            else:
                assert stream(image, present, host, token) == 35*BLOCK
            host.close()
            out = client.communicate(timeout=5)[0]
            assert client.returncode == (1 if fault else 2 if changed and mode=="check" else 0), out
            assert out.count(b"mock write request") == (36 if mode=="apply" and not fault else 0), out


run("check")
run("check", changed=True)
run("apply", changed=True)
for failure in ("map", "size", "short"):
    run("apply", fault=failure)

with tempfile.TemporaryDirectory() as d:
    html = Path(d) / 'progress.html'
    dashboard(html, 16, 32, 32, 128, 8, [470, 390, 165, 352], 8)
    page = html.read_text(encoding='utf-8')
    assert '<html lang="en">' in page
    assert 'Received over Ethernet' in page and 'Verified on SD card' in page
    assert '0.25 of 0.50 MiB' in page and '0.50 of 2.00 MiB' in page
    assert '50.00%' in page and '25.00%' in page and '64.0 KiB/s' in page
    assert 'refresh' in page and '165' in page
    dashboard(html, 32, 32, 128, 128, 8, [470, 390, 0, 0], 16)
    page = html.read_text(encoding='utf-8')
    assert page.count('100.00%') == 2 and 'refresh' not in page

print("PASS rescue stream, sparse blocks, check/apply, invalid and truncated input, progress")

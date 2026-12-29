"""Interactive serial logger for the Tang UART B in BIOS or IRIX (115200 8N1)."""
import json
import errno
import os
from pathlib import Path
import select
import sys
import termios
import time
import tty

def main():
    folder = Path(sys.argv[1])
    folder.mkdir(exist_ok=False)
    path = sys.argv[2] if len(sys.argv) == 3 else "/dev/cu.usbserial-1101"
    with (folder/"rx.bin").open("xb",buffering=0) as rx, (folder/"events.jsonl").open("x",buffering=1) as events:
        fd = os.open(path,os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
        saved = termios.tcgetattr(fd)
        try:
            tty.setraw(fd,termios.TCSANOW)
            attrs = termios.tcgetattr(fd)
            attrs[2] = termios.CS8 | termios.CLOCAL | termios.CREAD
            attrs[4] = attrs[5] = termios.B115200
            termios.tcsetattr(fd, termios.TCSANOW, attrs)
            print("OPEN", path, "115200", flush=True)
            while True:
                ready, _, _ = select.select((fd,sys.stdin),(),(),1)
                if fd in ready:
                    try:
                        data = os.read(fd,16384)
                    except OSError as e:
                        if e.errno not in (errno.ENXIO,errno.EIO): raise
                        data = b""
                    if not data:
                        print("DISCONNECT",flush=True)
                        return
                    events.write(json.dumps([time.time(),"rx",rx.tell(),len(data)])+"\n")
                    rx.write(data)
                    sys.stdout.buffer.write(data)
                    sys.stdout.buffer.flush()
                if sys.stdin in ready:
                    cmd = sys.stdin.readline().strip()
                    if not cmd or cmd == "close":
                        break
                    line = json.loads(cmd)
                    if isinstance(line,dict) and line.get("source") == "io.c":
                        # After stty -echo and cat > /var/io.c on the test console.
                        data = Path(__file__).with_name("io.c").read_bytes() + b"\x04"
                        assert all(len(x) < 240 for x in data.splitlines())
                        spacing = .0017
                    else:
                        data = line.encode("ascii")
                        spacing = .014
                    events.write(json.dumps([time.time(),"tx",rx.tell(),data.decode("ascii")])+"\n")
                    for byte in data:
                        os.write(fd, bytes([byte]))
                        time.sleep(spacing)
        finally:
            try:
                termios.tcsetattr(fd,termios.TCSANOW,saved)
            except (OSError,termios.error):
                pass
            os.close(fd)
if __name__ == "__main__":
    main()

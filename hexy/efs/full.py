"""Build the 1 GiB IP63 EFS from the full IRIX 6.5 O32 SDK and the tested IP63 EFS."""
import argparse
import concurrent.futures
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from proto import check, tree

arg = argparse.ArgumentParser()
arg.add_argument("--sdk", type=Path, default=Path("out/dev/usb-irix65"))
arg.add_argument("--candidate", type=Path)
arg.add_argument("--output", type=Path)
arg.add_argument("--multi", action="store_true", help="keep the N64 multi-user system and both gettys")
args = arg.parse_args()
if args.candidate is None:
    args.candidate = Path("out/ip63" if args.multi else "out/ip63/peripherals/rc4")
base = args.sdk / "irix.efs"
system = args.candidate / "root.efs"
out = args.output or Path("out/ip63/multi" if args.multi else "out/ip63/full-v2")
out.mkdir(parents=True, exist_ok=True)
cat = Path("out/macos-efs/efscat").resolve()
mkfs = Path("out/macos-efs/mkfs_efs").resolve()

def read(image, path):
    return subprocess.check_output([cat, image, path])

check(base.stat().st_size == 1 << 30, "expected make usb-rootfs65")
check(system.stat().st_size == 16 << 20, system)
elf_file = args.candidate / "unix.sd"
if not elf_file.exists():
    elf_file = args.candidate / "out/unix.sd"
kernel = elf_file.read_bytes()
check(read(system, "/unix") == kernel, "source /unix mismatch")
sdk = tree(args.sdk / "root.proto")
core = tree(Path("hexy/efs/root.proto"))
# Keep the SDK directory structure, including case-sensitive kit names.
remove = {"/sbin/n64input", "/sbin/lsusb", "/usr/bin/lsusb"}
if args.multi:
    # Keep IP64's init, SGI userland, PTYs, log devices and account database
    # together. Only the hardware-specific part comes from the IP63 fixture.
    remove.update(p for p in sdk if p.startswith(("/dev/joypad", "/dev/kbd", "/dev/mouse")))
    core = {p: v for p, v in core.items()
            if p in ("/unix", "/sbin/hinv", "/sbin/hxcheck")
            or (p.startswith("/dev/") and (p not in sdk or p in remove))}
    for tty in ("ttyd1", "tport"):
        check(sdk["/dev/" + tty][3] == "../hw/" + tty, tty)
        check(("/sbin/getty " + tty + " ").encode() in read(base, "/etc/inittab"), tty)
    check(b"is:2:initdefault:" in read(base, "/etc/inittab"), "expected N64 multi-user EFS")
else:
    remove.update(("/sbin/mixer", "/usr/bin/mixer"))
    remove.update(p for p in sdk if p.startswith("/dev/"))
paths = {p: v for p, v in sdk.items() if p not in remove}
for p, v in core.items():
    if p not in ("/usr/bin", "/usr/lib"):
        paths[p] = v
for p in ["/usr/bin", "/usr/lib", "/usr/include/sys", "/sdk"]:
    check(paths[p][0][0] == "d", p)
extra = {"/usr/include/sys/hx.h": Path("hexy/ip63/hx.h"), "/sdk/ip63-build": Path("hexy/efs/ip63-build")}
paths["/usr/include/sys/hx.h"] = ("---644","0","0")
paths["/sdk/ip63-build"] = ("---755","0","0")
paths["/usr/bin/hxcheck"] = ("l--777","0","0","../../sbin/hxcheck")
children = {}
for p in paths:
    parent = p.rpartition("/")[0]
    check(not parent or paths[parent][0][0] == "d", p)
    children.setdefault(parent, []).append(p)
for p in ["/usr/include/ultra64.h", "/usr/lib/libultra.a", "/usr/lib/libultra_d.a",
          "/usr/lib/libultra_rom.a", "/usr/src/PR", "/usr/local/n64kit", "/usr/lib/driver",
          "/usr/lib/cfe", "/usr/lib/ugen", "/usr/lib/uopt", "/usr/lib/as0", "/usr/lib/as1",
          "/usr/lib/uld", "/usr/lib/acpp", "/usr/lib/inst/ultra", "/usr/lib/crt1.o",
          "/usr/include/stdio.h", "/usr/bin/cc", "/sbin/make", "/sdk/Makefile"]:
    check(p in paths, p)
files = [p for p, v in paths.items() if v[0][0] == "-"]
links = {p: v[3].encode() for p, v in paths.items() if v[0][0] == "l"}

def sha(data):
    return hashlib.sha256(data).hexdigest()

def stage(item):
    index, path = item
    payload = (extra[path].read_bytes() if path in extra else
               read(system if path in core else base, path))
    if args.multi and path == "/etc/config/netif.options":
        check(payload.count(b"if1name=usbn0\n") == 1, path)
        payload = payload.replace(b"if1name=usbn0\n", b"if1name=te0\n")
    if args.multi and path == "/etc/init.d/network":
        # Keep the stock loopback and PTY setup. No remote login on the LAN.
        start = [s for s in payload.splitlines(True) if b"exec /usr/etc/inetd" in s]
        check(len(start) == 1, path)
        payload = payload.replace(start[0], b"    exit 0\n")
        check(b"/usr/etc/inetd" not in payload, path)
    filename = f"file{index:05}"
    (tmp / filename).write_bytes(payload)
    arch = ""
    if payload.startswith(b"\x7fELF"):
        check(payload[:7] == b"\x7fELF\x01\x02\x01", path)
        flags, = struct.unpack_from(">I",payload,36)
        check(not (flags & 0x20), path)
        arch = f"{flags:08x}"
    return path, filename, sha(payload), arch

def emit(parent):
    for p in children[parent]:
        fields = paths[p]
        name = p.rpartition("/")[2]
        if fields[0].startswith("-"):
            fields = (*fields[:3], names[p])
        yield " ".join([name, *fields])
        if fields[0].startswith("d"):
            if p in children:
                yield from emit(p)
            yield "$"

def verify(p):
    actual = read(tmp / "image",p)
    check(sha(actual) == sums[p], "EFS mismatch " + p)

def save(name, lines):
    (tmp / name).write_text("\n".join(lines) + "\n")

with tempfile.TemporaryDirectory(dir=out) as folder, concurrent.futures.ThreadPoolExecutor(6) as pool:
    tmp = Path(folder)
    print("Extracting", len(files), "files from SDK and IP63 images", flush=True)
    names, sums, elf = {}, {}, {}
    for p, file, digest, flags in pool.map(stage, enumerate(files)):
        names[p], sums[p] = file, digest
        if flags:
            elf[p] = flags
    sums.update({p: sha(v) for p,v in links.items()})
    save("root.proto", ["none", "2097152 32768", "d--755 0 0", *emit(""), "$"])
    save("files.sha256", [sums[p] + "  " + p for p in sorted(sums)])
    save("elf.tsv", [elf[p] + "\t" + p for p in sorted(elf)])
    save("sbin", sorted(p.split("/")[-1] for p in children["/sbin"]))
    print("Building IP63 EFS", len(paths),"entries",len(elf),"ELFs",flush=True)
    subprocess.run([mkfs,"-q","image","2097152","32768","1","32","30832","1","1","root.proto"],
                   env=dict(os.environ,SOURCE_DATE_EPOCH="946684800"), cwd=tmp, check=True)
    image = tmp / "image"
    check(image.stat().st_size == 1 << 30, "EFS length")
    subprocess.run([cat,"--space",image],check=True)
    subprocess.run([cat,"--check-o32",image],check=True)
    check(read(image,"/unix") == kernel, "target /unix mismatch")
    for _ in pool.map(verify,sums):
        pass
    with image.open("rb") as f:
        digest = hashlib.file_digest(f,"sha256").hexdigest()
    save("root.sha256", [digest + "  root.efs"])
    for name in ["root.proto","sbin","files.sha256","elf.tsv","root.sha256"]:
        (tmp / name).replace(out / name)
    image.replace(out / "root.efs")
    print("PASS all files and links verified",len(sums),digest)

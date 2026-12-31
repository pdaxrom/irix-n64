"""Independently compare the complete SDK and IP63 multi-user images."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import subprocess
import sys
from proto import check, check_mount_order, tree

base, target = map(Path, sys.argv[1:])
old = tree(base / "root.proto")
new = tree(target / "root.proto")
sdk = base / "irix.efs"
multi = target / "root.efs"

def read(image, path):
    return subprocess.check_output(["out/macos-efs/efscat", image, path])

def equal(path):
    if old[path][0][0] in "dc":
        check(old[path] == new[path], path)
        return None
    check(old[path][:3] == new[path][:3], path)
    return read(sdk, path) == read(multi, path)

removed = {"/sbin/lsusb", "/sbin/n64input", "/usr/bin/lsusb"}
removed.update(f"/dev/{kind}{i}" for kind in ("joypad", "mouse", "kbd") for i in range(4)
               if kind == "joypad" or i)
added = {"/dev/fb0", "/dev/audio", "/dev/hxctl", "/sbin/hxcheck", "/usr/bin/hxcheck",
         "/usr/include/sys/hx.h", "/sdk/ip63-build"}
changed = {"/unix", "/sbin/hinv", "/dev/kbd0", "/dev/mouse0",
           "/etc/config/netif.options"}
check(old.keys() - new.keys() == removed, ("removed", sorted(old.keys() - new.keys())))
check(new.keys() - old.keys() == added, ("added", sorted(new.keys() - old.keys())))
check(new["/unix"][:3] == ("---755", "0", "0"), "IP63 kernel permissions")
check(read(multi, "/unix") == Path("out/ip63/out/unix.sd").read_bytes(), "IP63 kernel")
for path in ("/etc/inittab", "/sbin/getty", "/sbin/suattr", "/usr/lib/iaf",
             "/lib/iaf/scheme", "/sbin/login",
             "/dev/ttyd1", "/dev/tport", "/usr/etc/proclaim", "/dev/hdsp",
             "/sbin/mixer", "/usr/lib/libaudio.so.1", "/etc/bcheckrc", "/sbin/fsck_efs",
             "/sbin/fsck", "/sbin/sgikopt", "/sbin/uadmin",
             "/etc/shadow", "/etc/passwd", "/etc/group"):
    check(path in old and path in new, path)
check(b"if1name=te0\n" in read(multi, "/etc/config/netif.options"), "DHCP")
check(new["/sbin/chkconfig"][:2] == ("---755", "0"), "chkconfig")
check(read(multi, "/etc/chkconfig") == b"../sbin/chkconfig", "chkconfig link")
inittab = read(multi, "/etc/inittab")
check(b"/sbin/ln -s /etc/config /var/config" in inittab, "flag directory")
for flag in ("network", "autoconfig_ipaddress", "inetd", "syslogd"):
    path = "/etc/config/" + flag
    check(new[path][:2] == ("---644", "0") and read(multi, path) in (b"on\n", b"off\n"), path)
check_mount_order(inittab)
check(read(multi, "/etc/mtab") == b"../var/mtab", "mount table link")
check(b"/sbin/uadmin 4 0" in read(multi, "/etc/bcheckrc"), "root remount")
check(any(line.startswith(b"in:23:wait:/sbin/sh /etc/init.d/network start ")
          for line in inittab.splitlines()), "multi-user network startup")
check(read(multi, "/etc/init.d/network").count(b"exec /usr/etc/inetd") == 1, "inetd startup")
services = [line.split() for line in read(multi, "/etc/inetd.conf").splitlines()]
for name in (b"telnet", b"ftp"):
    daemon = name + b"d"
    entry = [name, b"stream", b"tcp", b"nowait", b"root", b"/usr/etc/" + daemon, daemon]
    check([line[:7] for line in services if line[:1] == [name]] == [entry], name)
for binary in ("inetd", "telnetd", "ftpd"):
    path = "/usr/etc/" + binary
    check(new[path][:2] == ("---755", "0"), path)
with multi.open("rb") as image:
    check(hashlib.file_digest(image, "sha256").hexdigest() ==
          (target / "root.sha256").read_text().split()[0], "root checksum")
paths = sorted((old.keys() & new.keys()) - {"/unix"})
with ThreadPoolExecutor(4) as pool:
    results = dict(zip(paths, pool.map(equal, paths)))
different = {p for p in paths if results[p] is False}
check(different == changed - {"/unix"}, ("changed", sorted(different)))
print("PASS byte-identical N64 files and links", sum(v is True for v in results.values()))
print("Same directories and device nodes", sum(v is None for v in results.values()))
print("Changed", len(changed), *sorted(changed))
print("Added", len(added), *sorted(added))
print("Removed", len(removed), *sorted(removed))

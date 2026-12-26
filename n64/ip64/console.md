# IP64 consoles and network login

## Build and boot

Use the [network root inputs](../efs/README.md#prepare-the-input-files-once)
and a ReBSD tree with `sys/mips/n64/{si,joybus}.{c,h}`,
`sys/input/{kbd.h,kbdmap.c}`, `sys/usb/` and
`src/cmd/n64input/n64input.c`. The default checkout is
`$HOME/Work/N64/retrobsd`. Override it with `REBSD=/path/to/retrobsd`.

```sh
make -j6 multi-cart-kit check-multi
cd out/macos-efs/multi-cart
shasum -a 256 -c SHA256SUMS
```

Install the two files `irix.z64` and `irix.efs` in the cartridge ROMFS
root. The 13 MiB EFS (read-only by default) contains the matching unstripped `/unix`,
so keep the pair together. EFS stays on flash. The kernel allocates
pages for [writable /var](../README.md#writable-var) as needed.

The image defaults to IRIX run level 2. [Network startup](../efs/netstart)
starts Proclaim when the [configured interface](../efs/netif.options)
is present. The default is `usbn0`.
[Inittab](../efs/multi/inittab) starts two independent sessions through
the SGI `suattr`, `getty` and `/usr/lib/iaf/scheme` login program.
The two lines have separate STREAMS queues, termio settings and controlling
terminals. Each getty restarts on logout.

| Line | Input | Initial size |
| --- | --- | --- |
| `/dev/ttyd1` | N64cart UART, 115200 8N1, local echo and flow control off | 80 × 24 |
| `/dev/tport` | First Randnet-compatible keyboard and attached [USB HID keyboards](#usb-hid-input) in host mode | See below |

The UART remains the system console. Boot output also appears on TV until
the first open of `tport`. Opening a new TV session clears its screen.
For single-user maintenance set [`initstate=s`](bootenv.md#boot-mode)
and enter the root password on UART. SGI's `sulogin` invokes `/bin/su -`
to start the shell. The image installs `su` without a setuid bit.
The minimal `make ido-rootfs` and `make net-rootfs` test images keep
the direct UART shell and TV mirror.

Keep startup redirections on `/dev/console`. After a writable boot, SGI
`init` can replace the link to `/hw/console` with a device node. Opening
both names concurrently through distinct device nodes can leave the SGI
console driver (`irix/kern/io/cn.c`) without its underlying stream when
one closes. The kernel supports redirecting output to the
existing `/dev/console` node even after switching back to read-only EFS.

The login shell reads [`/etc/profile`](../efs/multi/profile) on both
consoles. It runs `/sbin/stty intr '^C'` on the current terminal,
following the SGI `root.profile` and `stdprofile` convention. The setting
applies again after logout when getty reopens the line. On usb2n64 use
**left Ctrl+C**. Backspace still sends Ctrl+H. To use DEL for one
session, run `stty intr '^?'`.

The first multiuser build creates random passwords for `root` and
`user` (UID 100) in the private host file
`out/macos-efs/accounts/passwords`. Keep that file separate from the kit.
The image contains the corresponding IRIX shadow entries. Builds reuse
this pair until the accounts directory is removed. A fresh build after
cleaning `out/` creates new credentials. Emulator tests use separate
accounts. Keep the USB Ethernet link private when running the multiuser image.

The [user build](../user/Makefile) compiles SGI getty, login and suattr
against the nonshared o32 runtime. It uses the original gettydefs,
capability defaults and login defaults. The [login](../user/login.patch)
and [suattr](../user/suattr.patch) adaptations require a kernel with MAC
disabled. The minimal kernel uses SAT stubs, so login can report a
failed audit write. The shell is `/sbin/sh`. The IP64 build calls SGI's
`setup_environ()` even without DCE, so each login sets its own `HOME`,
`LOGNAME`, `SHELL` and `PATH`. The default root path includes `/usr/etc`
for commands such as `ping` and `ifconfig`. The regular user path omits
that directory.

Each account starts in its own directory on the EFS root. `root` owns
`/root` and `user` owns `/usr/people/user`. Both directories have mode
0700. Run `cd` to return home. With the default read-only root, work in
`/var/tmp`. Boot with `rootrw=1` to save files in your home directory.

## Console commands

The standard, compiler and SDK images share the [IRIX tools](../efs/commands.mk).
Use `which -a ls` to list all matches in the current path. The SGI `which`
script runs under `/bin/csh` and lives in `/usr/bsd`. Keep that directory
in `PATH` when setting up the compiler.

| Task | Commands |
| --- | --- |
| Accounts and sessions | `passwd`, `id`, `whoami`, `who`, `w`, `uptime`, `logname`, `tty` |
| File transfer | [`ftp`](#ftp-file-transfers) |
| Shell and terminal | `csh`, `env`, `which`, `test`, `true`, `false`, `clear`, `tput` |
| Files and permissions | `pwd`, `mkdir`, `rmdir`, `cp`, `mv`, `rm`, `ln`, `touch`, `chmod`, `chown`, `chgrp`, `find`, `xargs`, `basename`, `dirname` |
| Editing and paging | `vi`, `view`, `ex`, `more` |
| Text and comparisons | `awk` (`nawk`), `egrep`, `fgrep`, `head`, `tail`, `sort`, `uniq`, `tr`, `cut`, `tee`, `printf`, `pfmt`, `diff`, `cmp` |
| Archives and binary data | `tar`, `gzip`, `gunzip`, `dd`, `od`, `cksum` |

Both `/tmp` and `/usr/tmp` point to `/var/tmp`. At boot, `init` creates
that directory with mode 1777 on the RAM disk. It is writable even with
a read-only root. Temporary files share the space used by logs and DHCP.
Check `df -k /var` for space and `df -i /var` for free inodes. Save persistent work on
a writable EFS and use `halt` before turning off power.

### Change a password

Boot with [`rootrw=1`](bootenv.md) and use the TV or UART console.
Run `passwd` as the account owner and enter the old password, then the
new one twice. As root, run `passwd user` to change the other account.
The IRIX 6.2 password format uses the first eight characters. Use
`passwd -s` to check the current account's status. Run `sync` and
log in again to verify the change.

The change updates `/etc/shadow` on this EFS. The Mac file
`out/macos-efs/accounts/passwords` still lists the initial passwords.
Installing a newly built root replaces the on-cartridge password database.
After a clean shutdown you can boot this same EFS with `rootrw=0` and
use the new password.

## Telnet login

In multiuser mode the network script configures `lo0` and starts
`/usr/etc/inetd` after Proclaim. It listens for Telnet on TCP port 23
and FTP on TCP port 21. Single-user mode starts neither listener.
**Both services send credentials and data in clear text.** Use a trusted,
isolated USB Ethernet link. Keep the ports private and use unique passwords.

On the TV or UART console, run `/usr/etc/ifconfig usbn0` and read the
`inet` address. From the attached computer, substitute that address
in the following example.

```sh
telnet 192.168.2.2
```

Sign in as `user` with its password from `out/macos-efs/accounts/passwords`.
Run `uname -a` and `ps -f`, then `exit` to close the session.
To stop accepting new connections for this boot, run
`/sbin/sh /etc/init.d/network stop` on a local root console.

`make inetd telnetd` builds SGI's `eoe/cmd/bsd/inetd.c` and
`eoe/cmd/bsd/telnetd`. The EFS build selects the matching entries from
SGI's `inetd.conf`, `inetd.conf.sec` and `services`. The small
[network startup script](../efs/multi/network) uses the `suattr`
capabilities from SGI's network script. The daemon launches `telnetd`
on demand. It uses the existing STREAMS PTY driver and the same
`/usr/lib/iaf/scheme` and shadow file as the local logins.
The [telnetd patch](../user/telnetd.patch) preserves the verified peer
name during terminal negotiation. When the IRIX resolver returns an
empty name for a numeric PTR record, login receives the peer's IPv4
address from the connection.

The controller clone `/dev/ptc` (10, 14) must open for writing.
The slave devices `/dev/ttyq0` through `/dev/ttyq3` (15, 0 through 3)
must allow ownership and mode changes. All five names point to
nodes created in RAM under `/var`. The SVR4 `/dev/pts` aliases point
to the same slaves. Available memory also limits active sessions.

The minimal kernel has SAT stubs. A connection can log
`satwrite failure: inetd` when the daemon tries to write an audit record.
Check `/var/adm/SYSLOG` for the separate login record with the client
address and account.

## FTP file transfers

The standard, compiler and SDK images include the IRIX 6.2 o32 client
`/usr/bsd/ftp` and server `/usr/etc/ftpd`. SGI's `inetd.conf` runs
`ftpd -l` on demand. The original `/etc/ftpusers` denies FTP login to
`root` and system accounts. There is no anonymous account.

Find the N64 address with `/usr/etc/ifconfig usbn0`. From an FTP client on
the attached computer, connect to that address as `user` and enter the
password at the prompt. The session starts in `/usr/people/user`.
Use binary mode for ROMs, executables and archives. For example, with a
writable root, run the following commands at the FTP prompt.

```text
binary
pwd
put hello.c
dir
get hello.c copy.c
bye
```

With `rootrw=0`, run `cd /var/tmp` before uploading. That space is
limited and volatile. On a Mac with curl, an upload to the writable
home directory and a download from it look like this.

```sh
curl --user user --upload-file hello.c ftp://192.168.2.2/hello.c
curl --user user --output copy.c ftp://192.168.2.2/hello.c
cmp hello.c copy.c
```

Replace the example address with the address from `ifconfig`. Use
`ftp://192.168.2.2//var/tmp/hello.c` for an absolute path. IRIX 6.2
supports PASV. Curl falls back to it when the server rejects EPSV.
On physical hardware a download can stall. If the remote file is
unchanged, resume the partial local copy with the same URL and `-C -`.

```sh
curl --user user -C - --output copy.c ftp://192.168.2.2/hello.c
cmp hello.c copy.c
```

The guest can also initiate transfers. Run `ftp HOST` from a writable directory on
the N64, log in to the remote FTP server, then use `binary`, `get` or
`put` and `bye`. Finish with `sync` and `halt` on the console before
turning off a writable system.

## Host name

The multiuser image installs SGI's `/etc/sys_id` containing `IRIS` and
builds `/usr/bsd/hostname` from `eoe/cmd/bsd/hostname.c`. At run level 2 or
3, [inittab](../efs/multi/inittab) runs `/etc/rc2.d/S20sysetup start`
as a `wait` entry, after mounting procfs and before Proclaim and both
gettys. This link points to SGI's unmodified `/etc/init.d/sysetup`.
The small image invokes this script directly without the other rc2
services.

`sysetup` reads `/etc/sys_id` and runs `hostname` through `suattr` with
`CAP_SYSINFO_MGT`. The stock getty expands `$HOSTNAME` in `/etc/gettydefs`
using `gethostname()`. The TV prompt is `IRIS login:` and the UART
prompt is `IRIS console login:`. Run `hostname` to verify the configured
name. The initial `uname -n` value can already be `IRIS` before the
host name has been set.

## System ID

IP64 uses the fixed system ID `0x00000000` for every cartridge. The
[kernel](IP64.c) returns 64 zero bytes for `syssgi(SGI_SYSID, buf)`.
`sysinfo(SI_HW_SERIAL, ...)` returns the decimal string `0`. This value
is shared by all IP64 systems and cannot identify an individual console.
Changing cartridges requires no system ID settings in SRAM or EFS.
The host name in `/etc/sys_id` is independent of this value.

## System log

After setting the host name, `sysetup` uses `suattr` to stop any existing
`syslogd` and start `/usr/etc/syslogd` with the IRIX capability set.
`make syslogd` builds the original SGI daemon, `/usr/bsd/logger` and
`/sbin/mknod`. The static build takes the TSIX routines required by
`syslogd` from the IRIX 6.5 C library sources.
The compiler and SDK images install the dynamically linked IRIX 6.2
`logger` from the installation media to save about 190 KiB on EFS.

IP64 allows the system console (58, 0) to open for writing on a read-only
root. Other character devices still require a writable filesystem for write opens. During `sysinit`, `mknod` creates the STREAMS clone device
`/var/adm/conslog` (10, 80, mode 0666) on writable EFS. Both `/dev/log`
and `/dev/conslog` resolve to it. The daemon opens `/dev/klog` (41, 0)
for reading, so that device can stay on the cartridge.

The [IP64 syslog.conf](../efs/multi/syslog.conf) sends kernel and user
messages directly to `/var/adm/SYSLOG`. This image omits SGI's optional
log filters and event monitor. The log shares the 128 KiB RAM volume
with login records and DHCP state. It has no rotation and resets at boot.

```sh
ps -ef | grep syslogd
logger -t test hello
cat /var/adm/SYSLOG
```

## Time synchronization

The multiuser image includes `/usr/etc/ntpdate` from the
[SGI Freeware NTP 4.1.1b source](https://ftp.zx.net.nz/pub/archive/sgi-freeware/source/ntp/).
The base IRIX 6.5.7 source tree contains `timed` and `timeslave`.
`make ntpdate` builds the unmodified Freeware client and its libntp
routines with [IRIX o32 settings](../user/ntpdate/config.h).

After installing the address, routes and DNS, [Proclaim](../user/ip64.h)
uses the first IPv4 time server in DHCP option 42. If the server list is
absent and DHCP supplied DNS, it resolves `pool.ntp.org`. This also works
when the first lease arrives after login. The one-shot command is
`/usr/etc/ntpdate -b -u -s -p 3 -t 2 SERVER`. It requests three samples
from an unprivileged UDP port, steps the clock and logs through syslogd.
If the pool lookup or server selection fails with status 1, Proclaim
tries `1.pool.ntp.org` once within the original deadline. A server
specified by DHCP takes precedence and disables the public pool.
Use a trusted network for this unauthenticated time source.

Proclaim caps the total wait at 12 seconds or the time left until the first
renewal, whichever is shorter. A timeout leaves the network configured
and boot continues. The lease start time is corrected for the clock
step using elapsed ticks from `times(2)`. Renewals do not run the client
again after the initial attempt. The board has no persistent clock.

```sh
date
grep ntpdate /var/adm/SYSLOG
```

## Processes

During `sysinit`, the SGI `/etc/mntproc` script mounts the kernel's
`proc` file system before Proclaim and the two gettys start. The EFS
prototype supplies the empty mount point and the `/debug -> proc` link.
The script uses `suattr` to grant the mount capability. The IP64
[mount command](../user/mount.c) supports `mount -t type special directory`
for file systems that need no extra mount data. After mounting `/proc`,
it checks the IP64 mount points with `statvfs` and writes the IRIX mount
table to `/var/mtab` via the `/etc/mtab` symlink. This works with either
value of `rootrw`.

Run `ps` for the current terminal or `ps -ef` for a full listing. The
SGI `ps` and `killall` sources build unchanged against the 6.5 procfs
headers. Both commands read `/proc/pinfo`. The [libc overlay](../user/mac_util.patch)
uses SGI's local label lookup because the o32 runtime lacks the name
service client. The image installs `ps` without setgid. Its
optional device cache under `/tmp` is volatile.

`kill` is a shell builtin. The external `/usr/bin/kill` is SGI's
`kill.sh` script and invokes the same builtin. Use `kill -15 PID` to
stop a single process. `killall -15 ping` targets **all** matching
processes. Always give IRIX `killall` a name for this use. With no
arguments it requests a system-wide kill outside the caller's process group.

## System monitoring

The multiuser, IDO and SDK images include these commands in both boot modes.

```sh
df -k / /var /romfs
df -i /var
uptime
w
du -sk /sbin /var
hinv
top -b -I -d 1 8
/usr/etc/netstat -p tcp
/usr/etc/netstat -p icmp
```

The [IRIX netstat build](../user/Makefile) uses the kernel's TCP/IP
statistics and interface layouts. Protocol counters come from
`sysmp(MP_SAGET, MPSA_TCPIPSTATS)` and work for both accounts.
Run the following as root to inspect kernel tables through `/hw/kmem`.
The binary has no set-group-ID bit. The device keeps mode 0600.

```sh
netstat -inq
netstat -an
netstat -rn
```

The queue columns in `-inq` describe the transmit queue. The private
eight-frame USB receive queue is separate. Its overflow increments
`Ierrs` on `usbn0`.

`df -k` reports free space in KiB. The three paths select the EFS image,
the RAM disk and the cartridge's ROMFS. Space inside EFS is independent
of space for new ROMs on the cartridge. `du -sk` reports allocated KiB for
each directory. Without `-k`, the IRIX tools count 512-byte blocks.

`uptime` is the IRIX link to `/usr/bsd/w`. Both report the logged-in
user count and one-, five- and fifteen-minute load averages from
`sysget`. The IP64 build uses the SGI `times()` path for elapsed time.
The first NTP clock adjustment can move the calendar years ahead of
the boot record in `utmp`.

`hinv` reports the physical [hardware inventory](#hardware-inventory),
including all 8 MiB of RDRAM.
`top` uses IRIX `sysget` and `/proc`. Its memory maximum excludes the
framebuffer reservation and varies with the video mode. Swap appears
when the development kernel has enabled compressed swap.

On UART the multiuser login sets `TERM=vt100`. Run `top -I -s 2` to
include idle processes and refresh every two seconds. Wait for the
second sample to read CPU percentages. Press `q` to quit. On the TV or
in a maintenance shell, use the batch command above for a single snapshot.
An 80-column video mode fits the process table.

## Hardware inventory

Use the matching kernel and `hinv` from the same build. IP64 uses the
IRIX hardware graph and the standard `SGI_INVENT` interface. The
[IP64 inventory definitions](ip64invent.h) extend the existing classes
and keep the IRIX o32 record layout. The IRIX command reads one snapshot
per invocation through `scaninvent`.

```sh
hinv
hinv -c disk
hinv -c graphics
hinv -c audio
hinv -v -t ai
hinv -d n64ai -u 0
hinv -d usbn
hinv -t usb
hinv -t hid
hinv -t joybus
hinv -t joybus -u 4
```

In host mode, `lsusb` and `hinv -t usb` list the currently enumerated
devices. See [USB inventory](usb-storage.md#usb-inventory) for port
numbers, link speed and the address filter.

The inventory includes the VR4300 and FPU, caches, memory, RCP revisions,
PI and SI, VI timing and framebuffer, and the onboard audio interface.
For the [audio interface](audio.md#hardware-inventory), `hinv -v -t ai` also
reports how many playback ports are in use and whether the master is muted.
The N64cart entry identifies the board and firmware size.
The capabilities line lists features advertised
by the firmware. The UART reports its selected mode and `usbn0` appears
only when the USB Ethernet driver attaches. The disk class includes the
detected flash capacity, the logical RAM disk size and compressed swap
when active. Use `df -k` to check free space.

Joybus units in `hinv` follow the **physical labels 1 through 4**.
Device paths and `n64input` use indices 0 through 3. For example, a
keyboard on the fourth connector appears as follows.

```text
Joybus port 4: Randnet-compatible keyboard (/hw/kbd3)
```

The [Joybus driver](joy.c) keeps a stable inventory record per port.
Each inventory read uses the SI IDENTIFY command, which does not read
keystrokes. Empty ports and failed probes are omitted. Run `hinv` again
after connecting, unplugging or moving a device. A controller, mouse,
Randnet-compatible keyboard or Voice Recognition Unit is identified by
name. Other nonzero IDs are shown in hexadecimal. A recognized device
can still lack a driver. Use `hinv -s -t joybus -u 4` in scripts to
test the fourth port. Exit status 0 means present and 1 means no match.

## Video modes

Set [boot environment](bootenv.md) variables in the N64cart save SRAM.
The default works with empty SRAM. Changing either setting takes effect
at the next boot with the same ROM.

| `videotiming` | TV cells | VI pitch in pixels | `videodepth=16` | `videodepth=32` |
| --- | --- | ---: | ---: | ---: |
| `320x240` | 40 × 26 | 340 | 160 KiB | 320 KiB |
| `640x480` | 80 × 56 | 680 | 640 KiB | 1,276 KiB |

Memory figures include page alignment. The 8 × 8 libdragon font fills
the logical width. Each scanline has another 10 or 20 pixels at each end
to protect the edge characters from TV cropping. VI resamples the entire
line into 640 output clocks. The top and bottom margins each use 16 lines.
The interlaced mode switches origin by one scanline on alternate fields.
The renderer writes to one uncached buffer and keeps a character copy
for scrolling. This is a text console without SGI graphics ioctls.

## Controller ports

The [Joybus driver](joy.c) uses the [ReBSD SI and Joybus code](joybus.patch)
and exposes the same state structures through read and ioctl. Ports are
numbered 0 to 3. The TV line scans the keyboard at up to 50 Hz and searches
for a replacement twice per second when disconnected. Raw keyboard access
is restricted to root. On the console port, a raw query shares the latest
keyboard sample and an LED change goes out on the next poll.

```sh
n64input list
n64input joypad 0
n64input mouse 1
n64input kbd 3
n64input kbd-led 3 5
```

`n64input list` and the hardware inventory each issue one IDENTIFY
per port. The stock ReBSD utility prints the ID and status, `none` for
an empty port, or an error for a failed ioctl. Check the output when
testing a device. A per-port error can still leave the exit status at 0.

The example uses the gamepad on the first port, the mouse on the second
and the keyboard on the fourth. The device names are `/dev/joypad0`,
`/dev/mouse1` and `/dev/kbd3`. The N64cart USB connection remains
available for CDC ECM networking.

## USB HID input

Select [`usbmode=host`](bootenv.md) and use a powered adapter or hub.
USB keyboards feed the TV console alongside Joybus keyboards. UART
keeps its own login. The TV uses the ReBSD US keyboard map, including
Shift, Control, Caps Lock, cursor keys and Backspace. Both USB and
Joybus keyboards start repeating a held key after 500 ms, at up to
25 repeats per second. Shift and Control changes apply to the next
repeat. Modifier and lock keys do not repeat. Releasing the key,
disconnecting the keyboard or closing the TV session stops the repeat.
The console timer generates these characters independently of the
USB report rate. Raw reads still report the physical keyboard state.

Each USB keyboard starts with Caps Lock, Num Lock and Scroll Lock off.
Pressing a lock key toggles the corresponding LED once. Holding the key
or receiving a duplicate report leaves the LED unchanged. Caps Lock
follows the keyboard mapper. Num Lock and Scroll Lock control the
indicators only. They do not change keypad translation or pause output.

The USB worker sends `SET_REPORT` on the keyboard interface's control
pipe. It uses the LED positions and Report IDs declared in the Output
items, or the standard one-byte layout in boot mode. See
[USB HID 1.11, sections 7.2.2 and B.1](https://www.usb.org/sites/default/files/hid1_11.pdf)
and the [LED usage page](https://www.usb.org/sites/default/files/hut1_5.pdf#page=98).
The driver tracks up to eight Output IDs per interface and accepts
reports up to 64 bytes including the ID. It skips reports that also
control unrelated functions. Compose and Kana stay off. If a device
rejects a write, the driver logs the first failure for that interface
and continues processing input.

Use `lsusb -t` for the physical topology and `hinv -t hid` for the
functions currently attached. The device address links the two views.
For example, a receiver with two interfaces may appear as

```text
USB HID keyboard: device 2 interface 0 (/hw/ukbd0)
USB HID mouse: device 2 interface 1 (/hw/umouse0)
```

An integrated touchpad can share both the address and interface number
with the keyboard. The [interface driver](usbhid.c) reads the HID report
descriptor for each interface. The [decoder](hidreport.c) tracks Input
fields by application collection and Report ID. A keyboard or mouse
with subclass and protocol zero uses its declared report format. If
descriptor parsing fails, only an interface advertising a boot keyboard
or mouse can switch to its fixed boot format via `SET_PROTOCOL`.

```sh
n64input list
n64input ukbd 0
n64input umouse 0
n64input ugamepad 0
```

Each command samples the current state. Raw keyboard reads require
root. The mouse and gamepad nodes are readable by ordinary users.
The three unit ranges each run from 0 to 3 and are independent of
Joybus port numbers. Check inventory again after unplugging devices.
An empty slot returns `ENODEV` on read.

In the 6.5 SDK, include `<sys/ip64hid.h>` and read one
[`struct ip64_hid_state`](include/sys/ip64hid.h) from the selected
`/hw` node. The structure uses native byte order. `sequence` counts
reports for this function since attachment.

* Keyboard state uses the HID keyboard usage bitmap, including modifiers.
* Mouse motion and vertical wheel deltas accumulate until a read consumes
  them for all readers. Buttons retain their last state. Absolute touchpad
  input tracks the first contact and starts a fresh baseline after lift.
* Gamepads and joysticks expose up to 32 buttons, eight raw axes and
  a hat switch. A centered hat reads as -1.

The driver supports up to eight applications per interface and one
interrupt IN endpoint per interface. A report must fit a single packet
of up to 64 bytes including any ID. The report descriptor limit is
2048 bytes. Multitouch gestures, vendor-specific protocols such as
XInput and gamepad output effects are outside this driver.

### Composite receiver on hardware

On an 8 MiB NTSC N64 with kernel `12260833` and the 48 MiB IDO 7.1 SDK
image, the `214b:7000` hub carried a flash drive on port 1, an RTL8150
on port 2 and a `062a:4101` receiver on port 3. The receiver exposed a
keyboard on interface 0 (IN 0x81, 8 bytes) and a mouse on interface 1
(IN 0x82, 7 bytes). Both interfaces advertise boot capability. See the
[ares tests](../ares/README.md#usb-hid-test) for non-boot devices.

The TV echoed `Usb64` while a separate UART login sampled the mouse.
The left button changed from 1 to 0, both axes moved and the wheel
reported motion. Two consecutive reads by `user` at sequence 550 gave
motion (370, 17) and then (0, 0). The raw keyboard denied that account
access. Moving the receiver to port 4 restored both functions as
`ukbd0` and `umouse0`. The first 65 mouse reports there accumulated
motion (-34, -45). The keyboard received 14 reports after reconnection.

Holding a USB keyboard key on the TV console produced repeated characters
on the same N64 with `irix-ip64.z64` built from commit `314e293`. The SDK
EFS was unchanged. Both kernels reported `12260833` in `uname -a`.
To identify the tested ROM, run `cksum /romfs/irix-ip64.z64`. Its
checksum was `769275400` and its size was 2,064,384 bytes.

On the same N64, the Caps Lock, Num Lock and Scroll Lock LEDs all
worked with the updated `irix-ip64.z64` (POSIX `cksum` `3548145374`,
2,064,384 bytes). The SDK EFS and boot settings were unchanged.

## Hardware check

On an 8 MiB NTSC N64, N64cart Manager 2.0 (`ea098ef`, firmware 1.13)
loaded `kernname=/unix`, `videotiming=640x480` and `videodepth=16`
from the SRAM record. IP64 reported `fb=00760000` and mounted the
earlier 8 MiB EFS root and the writable 128 KiB `/var`. Two concurrent root
logins reported 80 × 56 on the TV line and 80 × 24 on UART. The gamepad
and Randnet keyboard appeared on ports 0 and 1. UART logout returned to
getty. Proclaim acquired a lease from Mac Internet Sharing and all three
ICMP requests in each direction received replies.

With the 9 MiB multiuser EFS and the same ROM, Mac Internet Sharing
provided a 3600-second lease and DNS at `192.168.2.1`. The boot log
showed a single `ntpdate` step. Over UART, `date -u` reported
`2026-12-23 08:52:46` within the Mac's UTC measurement interval of
`08:52:44` to `08:52:46`. Proclaim remained running under PID 1.

With the first Telnet image, a Mac connected to the N64 at
`192.168.2.3` over USB Ethernet. Two `user` sessions ran on `ttyq0`
and `ttyq2` while `ttyq1` was in use. Ctrl+C interrupted `cat` and a
fresh login reused `ttyq0` after logout. The first image lacked a
Telnet login path, and the boot time server selection failed. Running
`/usr/etc/ntpdate -b -u -s -p 3 -t 2 pool.ntp.org` from UART brought the
clock into agreement with the Mac.

The next hardware boot used the queued USB receiver and the updated
login environment. Proclaim started `ntpdate` after DHCP and the first
server supplied the time. The guest and Mac both showed
`2026-12-23 09:47:52` UTC at the end of the root Telnet test. UART
reported one `inetd` under PID 1 and zero configuration errors from
`inetd -s`. Both `root` and `user` logged in from the Mac in succession
on `ttyq0`. Both sessions set `REMOTEHOST=192.168.2.1` and SYSLOG
recorded the client address. As root, `ping -n -c 3 192.168.2.1` and
`ping -c 3 ya.ru` received all three replies each, at 8 ms and
47–48 ms respectively. After logout the listener remained and the
per-connection processes exited.

### UART input during cartridge reads

On an 8 MiB N64 with firmware 1.13, `usbmode=host` and the 48 MiB
SDK root, run `cat /romfs/irix-sdk.z64 >/dev/null &` followed by
`cat` on UART. Send one printable line per write at 115200 8N1,
terminated with CR. Compare the echo and the line returned by `cat`
before sending the next line. Repeat with `stty -echo` and restore
`stty echo` after EOF. Count a late response separately from a mismatch.

Before the fix, 420 lines passed with no background read. Under load,
101 of 128 lines lost bytes and six more exceeded the 140 ms read
timeout. The 32-byte PL011 RX FIFO can fill while PI interrupts are
masked. The `overlap` test in `make ares-io` reproduces that overrun
when the shell loads `ls` from EFS.

With [periodic RX service during SPI](flash.c), all 256 direct writes
(63, 95, 127 and 191 characters, echo on and off) matched. Six gaps
between reads exceeded 140 ms, with a maximum of 499 ms. Allow time
for the IRIX reader to run before retrying a command. Another 160 lines
through picocom matched during a ROM read. During 80 more lines,
`cksum /romfs/irix-sdk.z64` on IRIX matched the host checksum.

On the writable SDK root, running without any background readers still
produced pauses of up to 480 ms. With echo enabled, the terminal could
receive the full echo before the pause. A native echo loop sampled
`sysmp(MP_SAGET, MPSA_SINFO, ...)` after each of 720 lines of 127 bytes
with terminal echo disabled. All eight gaps above 140 ms coincided with
increases in `bwrite`, and those were the only increases. The longest
gap was 506 ms. All 720 lines matched.

EFS used to dirty the cartridge inode on a read. IRIX could then flush
that inode seconds later while the UART reader waited to run. The
[rootatime setting](romfs.md) controls these updates. A separate
[ares test](../ares/README.md#uart-latency-test) measures concurrent
ROMFS readers without writable EFS traffic.

The following hardware comparison used the same writable 48 MiB IDO
image on both boots, with the RTL8150 active on the new kernel. Each
background reader ran `cat /romfs/irix-sdk.z64 >/dev/null`. The host
waited for each line before sending the next. The times are the longest
waits for data at the Mac serial port, including the wait for the first
byte. All lines matched with echo both on and off.

| Background readers | Lines per kernel | Before | With shared reads and default `rootatime=0` |
| --- | ---: | ---: | ---: |
| 0 | 512 | 480 ms | 36 ms |
| 2 | 336 | 535 ms | 66 ms |

Repeating the 720-line native test with the new kernel gave a maximum
gap of 31 ms and no mismatches. The system-wide write counter rose
twice without a long stall. It counts writes to all devices, including
the RAM disk. In ares, the same writable EFS test with a clean shutdown
used 19 NOR erases by default and 38 with `rootatime=1`.

These figures apply to a running `cat`. With two background readers and
the SDK root in ares at 250 PI cycles, the first reply including `exec`
took 299 ms, up from 199 ms. The longest subsequent reply fell from
92 ms to 26 ms. The physical test starts timing after launching `cat`.

### FTP, home directories and RAM disk inodes

On the 48 MiB MIPSpro 7.30 and SDK 2.0L image with `rootrw=1`, UART
logins started in `/root` and `/usr/people/user`, both mode 0700. Both
owners could write to their directories. `uptime` and `w` agreed on
elapsed time and the three load averages. While a transfer was active,
`who` showed one console user and an FTP session.

The 512 KiB RAM disk had 186 usable inodes. With the regular user
logged in, `df -i /var` showed 162 free. A new directory with 48 empty
files reduced that to 113. Removing them restored all 162.

Mac curl over N64cart CDC ECM and the guest FTP client on loopback
both transferred a 9,076-byte binary. The Mac used PASV and the guest
used PORT. File comparisons passed in both directions. The server also
accepted directory listings and file deletion.

Larger transfers over USB were slow. Uploading the same 103,432-byte
binary to the home directory took 46.8 seconds and uploading it to
`/var/tmp` took 55.1 seconds. Both copies matched `/usr/bsd/ftp` on
the console. The first downloads stopped at 46,336 bytes in 90 seconds
and 52,128 bytes in 240 seconds respectively, when curl reached the
test time limits. Two REST requests per file completed both downloads.
Both SHA-256 hashes matched the original. The slowdown occurred on both
storage paths.

### USB host Ethernet on hardware

With firmware 1.13, the IDO 7.1 SDK image and `usbmode=host`, a
`214b:7000` hub carried a `1005:b113` flash drive on port 1 and a
`0bda:8150` RTL8150 on port 2. The kernel read all four GPT partitions
and Proclaim configured `usbn0` with a 24-hour lease and a default route.
To check a 128-byte Ethernet frame, full MTU and shared hub use, set
`gateway` to the DHCP router and run

```sh
ping -n -c 3 -s 86 "$gateway"
ping -n -c 3 -s 1472 "$gateway"
ping -n -c 5 "$gateway" &
dd if=/hw/rdisk/usb0 of=/dev/null bs=4096 count=4
wait
netstat -in
```

All eleven requests received replies. The raw read returned 16 KiB
and the interface reported zero input and output errors. The Mac also
received six replies to six 1472-byte pings during the UART test.
Older SDK images have a fixed CDC ECM label in `hinv -d usbn`. Check
the driver banner and `lsusb` on those images.

#### RTL8150 under FTP load

Use a file in `/var/tmp` to keep flash writes out of the timings. On
the 1 MiB SDK RAM disk the test used a 512 KiB binary, passive FTP,
one connection per transfer, and a byte comparison after each round
trip. Record `ifconfig -v usbn0`, `netstat -inq`, and `netstat -s -p tcp`
before and after each batch.

With the original host driver a stalled download stopped after 35,664
bytes even with `ifconfig usbn0 sspace 16384 rspace 8192`. The queue was
empty and `drop` stayed at 13 while `Oerrs` rose from 59 to 99. The
smaller socket buffers prevented the single-stream queue overflow but
could not recover Bulk OUT.

After adding MAC recovery, all 12 round trips completed. The queue
dropped no packets. There was one output error and six input errors.
At offsets 64, 1024, 1152 and 1472 of 1514-byte frames, SIE_STATUS was
`0x205` or `0x209` and the OUT buffer still had AVAIL and FULL set.
The snapshot showed no handshake, STALL or hardware RX_TIMEOUT. It
does not establish why the controller made no progress. The
[ares test](../ares/README.md#usb-host-test) reproduces the final
42-byte case and requires a retry with the same PID.

With the OUT packet retry (RTL8150 V2), 24 uploads and 24 downloads
of 512 KiB completed on the same hub. All 24 downloaded files matched.
The average rates including FTP setup were 128.1 KiB/s to the N64 and
179.4 KiB/s to the Mac. There were no queue drops, output errors or
adapter resets. Seven input errors remained. In the isolated batches
of 12 transfers each, uploads raised `Ierrs` from 5 to 7 and downloads
left it unchanged. The first four logged Bulk IN timeouts occurred at
offsets 896, 896, 1408 and 1472 in the 1536-byte receive buffer.

In those four samples `SIE_STATUS` was `0x205` or `0x209`, with no
`RX_TIMEOUT` or `DATA_SEQ_ERROR` bit. The driver had reached its own
deadline. The sequence errors appeared on later IN requests. The
[RP2040 USB errata, section B.5](https://pip-assets.raspberrypi.com/categories/814-rp2040/documents/RP-008371-DS-2-rp2040-datasheet.pdf#page=606)
cover buffer selection on periodic endpoints (E3) and EPX (E4). The
driver already handles both. E15 describes device mode.

[E16](https://pip-assets.raspberrypi.com/categories/814-rp2040/documents/RP-008371-DS-2-rp2040-datasheet.pdf#page=608)
can lose status events such as `TRANS_COMPLETE` in either mode when
`clk_sys` is too slow. Raspberry Pi recommends at least 52.8 MHz for
the 48 MHz USB clock. For the test cartridge's MX66L1G45G (JEDEC
`c2 20 1b`), N64cart `fw/main.c` at `ea098ef` requests 364 MHz.
This is a source setting. The test did not measure the actual clock
or establish a silicon fault.

The [host controller](usbhost.c) now preserves the received prefix
while it retries an untouched network buffer with the same DATA PID.
On a late completion it checks BUFF_STATUS and the E4 selector before
reusing EPX. The 100 ms receive timeout applies to each packet, including
its retries. The first poll may return empty on NAK. After an error in
a partial frame the network driver discards the tail through the next
short packet. A `slow IN` report indicates a completed frame that took
at least 100 ms. `ticks` and `packet` in a bulk report measure time since
the start of the transfer and of the affected packet, in 10 ms ticks.

On the same N64, hub and RTL8150, V3 (kernel `12251537`) completed
the V2 workload with the same 512 KiB file. The first 12 uploads
alternated with downloads. The remaining batches were four downloads,
twelve uploads and eight downloads. All 24 downloads matched the Mac
source. Including FTP setup, uploads averaged 126.9 KiB/s and downloads
182.4 KiB/s. Input errors fell from seven to zero. Output errors, queue
drops and adapter resets stayed at zero.

The UART log showed two recovered `DATA_SEQ_ERROR` events at offset
zero (`SIE_STATUS=0x80000205`). There were no logged Bulk IN timeouts
or slow frames. TCP retransmitted one 73-byte segment. This run did
not reproduce the original mid-frame stall, so it cannot distinguish
the effect of the shorter poll interval from the new retry and timeout
handling. The ares tests exercise those failure paths separately.

A separate run added four FTP round trips while the Mac sent 155
ICMP echo requests with 1472-byte payloads at 200 ms intervals.
All four files matched and all 155 replies arrived. Round-trip time
averaged 37.3 ms and peaked at 246.9 ms. TCP recorded one additional
retransmission timeout. The USB driver logged no new recovery events
and `Ierrs`, `Oerrs` and `drop` stayed at zero.

#### Diagnosing TCP timeouts on the RTL8150

Compare deltas from `netstat -s -p tcp` and `netstat -inq` on the
same boot. IRIX counts expirations of `TCPT_REXMT` in
`bsd/netinet/tcp_timer.c`. The data retransmit counters in
`bsd/netinet/tcp_output.c` count segments with payload. A SYN-ACK
retry can therefore increment the timer counter with zero additional
data bytes. Neither counter measures USB transactions.

For a more precise test, sample `MPSA_TCPIPSTATS` using `sysmp(MP_SAGET)`
as in `netstat`. Use `AF_RAW` with `RAWPROTO_SNOOP` on `usbn0` to
timestamp incoming IPv4 TCP headers for the test peer. Keep the
capture length at 40 bytes after the Ethernet header. Track each
client port separately. On the Mac, capture only the first 54 bytes
on Ethernet, restricted to the two IPv4 addresses and TCP port 21.
Match by port and relative sequence number, since the clocks differ.
Compare the intervals within each trace.

On V3 a new FTP control connection showed a 2012 ms gap from SYN to
ACK at the IRIX interface. The timer expired once in that interval,
with zero extra payload bytes. In a separate test, 104 passive
downloads of the same 102400-byte `bench.bin` over four control
connections produced one 73-byte retransmission. The Mac received
the original 73-byte FTP 150 reply 32.6 ms after RETR. IRIX saw
the corresponding ACK 361 ms after RETR. The longest pause between
data reads in that transfer was 29.9 ms. All files matched.

In a simultaneous capture of 226 further downloads the Mac saw 227
FTP 150 segments. For transfer 114 the original and repeated segment
had identical TCP sequence numbers, 308.994 ms apart. The Mac recorded
the outgoing ACKs 54 and 55 microseconds after each copy. IRIX recorded
one matching ACK, 320 ms after RETR. This locates the missing ACK
between the Mac capture point and the IRIX receive trace. The traces
cannot identify the specific link or device that lost it.

In the same run the Mac retried two 16-byte commands. During the
second retry the RTL8150 log reported an IN error at offset zero
with `SIE_STATUS=0x80040205` and `EPX_BUFFER=0xc040`. IRIX received
1839 of 1840 concurrent echo requests, and answered all it received.
The interface counted one input error. The isolated errors were
insufficient to attribute every missing packet to a single cause.

The former driver rejected DATA_SEQ_ERROR before checking for a
completed IN. The [rtlseq test](../ares/README.md#usb-host-test)
reproduces a dropped buffer and PID mismatch with this status.
After STOP, the driver now checks EPX ownership and the selected
buffer's PID. When DATA_SEQ_ERROR is the only error, a completed
packet with the expected PID can be consumed once. A stale PID
requires a retry, within the original budget. The TCP timers are
unchanged.

With that completion fix alone (V4), 226 of 226 files matched. Both
interface error counters and the transmit queue drop count stayed
at zero. The host retried two FTP commands. IRIX counted three TCP
timer expirations, including two 1448-byte retransmissions. The third
coincided with a 6009 ms delay between SYN and ACK on a data connection.
IRIX received and answered 1837 of 1840 concurrent ICMP requests.
Without FTP, the same 1840 requests all arrived and the Mac received
each reply once. Both runs used one request every 25 ms and rotated
through payloads of 12, 18, 19, 28, 80, 82, 83 and 128 bytes.

The RP2040 [NAK_POLL register](https://pip-assets.raspberrypi.com/categories/814-rp2040/documents/RP-008371-DS-2-rp2040-datasheet.pdf#page=397)
defaults to a 16 us retry interval at full speed. An empty network
IN is cancelled by software, so a hardware retry can race the STOP
command over PI. V5 gives STOP one full-speed frame (1000 us) before
the first automatic retry on this poll. It sends STOP immediately
on NAK. The original register is restored after the first packet,
including cancellation and error paths. No delay is added to a
successful IN. USB storage and subsequent packets of a frame retain
the previous setting.

#### Checking the NAK interval on hardware

On the same N64, hub and RTL8150, the V7 control build omitted only
the NAK_POLL accesses in `bulk()`. Before this change, the rebuilt
stripped ELF matched V7 byte for byte. Each configuration ran two
sets of 226 passive FTP downloads from the RAM-backed `/var`, using
ten control connections per set. The Mac compared every 100 KiB file
with the original. Each set included 1840 concurrent ICMP requests
using the sizes and pacing above.

| Measurement across both sets | V7, 1000 us on first IN | Control, 16 us |
| --- | ---: | ---: |
| Downloads verified | 452 | 452 |
| IRIX retransmission timeouts | 0 | 5 |
| IRIX retransmitted payload bytes | 0 | 3042 |
| Mac control retransmissions during RETR | 0 | 5 |
| Longest RETR to FTP 150 in ms | 45.5 | 5870.8 |
| ICMP replies | 3680 | 3680 |

The control retransmitted two 1448-byte segments and two 73-byte
replies. The fifth timeout coincided with a 5880 ms SYN to ACK gap
on a data connection. The Mac had requested ECN on the control runs.
With ECN disabled on the test sockets to match V7's SYN flags, another
226 downloads on the control build produced three more IRIX timeouts
and two Mac command retries. IRIX received and answered 1839 of 1840
echo requests. Interface errors and queue drops stayed at zero.

The [ares rtlseq test](../ares/README.md#usb-host-test) also flagged
an automatic retry before STOP on the control build and passed on V7.
This comparison supports keeping the longer initial retry interval.
It does not locate every lost ACK.

#### RTL8150 throughput on V7

On an 8 MiB N64 with the hub and RTL8150, the Mac uploaded a 512 KiB
random file to the RAM-backed `/var/tmp` and downloaded it for a byte
comparison. Each set of five cycles used one passive binary FTP session
and fresh data connections. The first and last bytes changed each cycle.
All 50 comparisons passed. Rates in KiB/s use total payload divided by
total time from FTP 150 to 226, excluding connection setup. The last
column counts Mac TCP retransmissions on upload data sockets only.

| IRIX rspace / sspace (KiB) | Cycles | Mac to N64 | N64 to Mac | Mac retransmissions |
| --- | ---: | ---: | ---: | ---: |
| 8 / 16 (default) | 10 | 161.1 | 248.2 | 10 |
| 9 / 16 | 5 | 156.6 | 248.5 | 10 |
| 10 / 16 | 10 | 179.6 | 249.1 | 17 |
| 12 / 16 | 5 | 173.4 | 248.1 | 8 |
| 14 / 16 | 10 | 190.7 | 247.7 | 18 |
| 16 / 16 | 5 | 196.2 | 248.2 | 22 |
| 8 / 20 | 5 | 161.9 | 248.0 | 7 |

IRIX recorded zero TCP retransmission timeouts, retransmitted data
packets, interface errors and transmit queue drops. Mac retransmissions
alone cannot distinguish a lost segment from a delayed ACK.

For bulk uploads, try `ifconfig usbn0 rspace 14336` as root before
opening a new connection. Both runs improved throughput (189.8 and
191.6 KiB/s). Going to 16 KiB gained another 3% but more than doubled
Mac retransmissions per upload. IRIX rounds the socket sizes down to
whole segments during setup. With a 1448-byte MSS the default buffers
held five receive and eleven send segments. The test restored the
defaults with `ifconfig usbn0 rspace 8192 sspace 16384`.

With the defaults, a 1 MiB TCP stream in each direction without file
I/O reached 176.1 KiB/s into the N64 and 257.6 KiB/s out. A separate
[local storage test](romfs.md#local-storage-throughput-on-v7) measured
much higher rates in RAM and much lower rates on the cartridge.

One run each at 8 and 14 KiB sampled the IRIX CPU and TCP counters
with `sysmp` about every 250 ms. Samples with over 18,000 payload bytes
in one direction and none in the other showed two different limits.

- On receive, idle time fell from 38% to 17% with the larger buffer.
  The [driver](usbn.c) schedules the first queued frame for delivery
  one tick later. After an empty poll the [USB worker](usbdisk.c) can
  also sleep for one tick (10 ms). Earlier delivery of a bounded batch
  after releasing PI could reduce ACK latency.
- On transmit, idle time stayed below 1% and the kernel accounted for
  about 98% of CPU ticks at the defaults. Increasing the send buffer
  gave no gain. The [host controller driver](usbhost.c) handles a
  1514-byte frame in 24 transactions at 64 bytes per packet. It packs
  bytes into words and accesses USB DPRAM over PI one word at a time.
  Profile the copy and controller polling separately before changing
  the packet path.

### USB Ethernet transmit queue

The original IP64 driver freed each new mbuf chain while EP2 IN was
busy. The [burst test](../ares/README.md#usb-network-test) reproduces
that loss on the old ROM. ReBSD keeps the chains in `if_snd` and starts
the next transfer on completion. The [IP64 driver](usbn.c) uses the same
queue and restarts it after the controller releases PI.

For a hardware comparison the first queued SDK kernel used the same
48 MiB EFS read-only, with a 512 KiB RAM disk. Mac curl in passive mode
downloaded the 103,432-byte `/usr/bsd/ftp` directly from EFS in 47.32 s
and an identical copy from `/var/tmp` in 93.75 s. Both completed in one
session and matched the host file byte for byte. An upload timed out
waiting for the final FTP response even though the file subsequently
matched. A repeat with a longer response timeout took 79.05 s.

Thirty isolated pings with 1,472 bytes of payload all returned. During
a slow download, only 10 of 42 small probes returned. The IRIX TCP
statistics showed retransmissions and no bad TCP checksums. Temporarily
reducing both interface socket buffers to 2,048 bytes allowed one
upload to finish in 1.08 s. Downloads still stalled. The test restored both
overrides to zero. The kernel keeps the original IRIX TCP defaults.

With the additional `USB_CTRL` read to rearm the interrupt after starting
EP2 IN, the same N64 completed all transfers without timeouts or REST.
The table gives medians of three passive binary transfers per direction
between the Mac and `/var/tmp`. Each curl invocation opened a new session.
The elapsed time includes login and connection setup.

| Bytes | Mac to N64 | N64 to Mac |
| ---: | ---: | ---: |
| 103,432 | 0.728 s (139 KiB/s) | 0.814 s (124 KiB/s) |
| 310,296 | 1.564 s (194 KiB/s) | 1.753 s (173 KiB/s) |

All round trips matched byte for byte. A separate 103,432-byte download
directly from EFS took 0.822 s and also matched the Mac copy.

During repeated 310,296-byte transfers the Mac sent 42 pings with a
24-byte payload at 250 ms intervals per test. It received 42 replies
during uploads to the N64, 36 during downloads from the N64 and 40 when
alternating directions. Some probes still went unanswered under load.

### USB receive queue

On the same hardware the kernel at `e9fe399` received 38 out of 42
echo requests during seven 310,296-byte downloads. IRIX generated 38
replies and the Mac counted 38. The interface reported 246 more input
errors and no output errors. No TCP data segments were retransmitted.

For a repeatable load, the Mac downloaded the 356,956-byte IP64
`netstat` binary six times from `/var` while sending 42 echo requests.
The private RX queue's drop count rose from 536 to 709. The interface
input error count rose from 855 to 1,086. The RX queue accounted for
173 of those 231 errors. All 40 requests that reached ICMP elicited
replies and all 40 arrived on the Mac.

With EP1 OUT paused on a full queue, the same N64 and read-only SDK EFS
passed both download runs. Each file matched the host binary. Elapsed
times include FTP setup. The two runs used ping intervals of 250 ms
and 100 ms respectively.

| Downloads | Median KiB/s | Echo replies | RX queue drops | TCP data retransmissions | Increase in Ierrs |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 6 | 184 | 42/42 | 0 | 0 | 64 |
| 17 | 183 | 300/300 | 0 | 0 | 226 |

Without FTP, all 120 short and 120 full-MTU echo requests returned.
The Mac sent 259 frames between the two interface samples, including
background traffic. The N64 received 259 frames and reported seven
additional input errors. The controller and interface share the
`Ierrs` counter. Nine more upload/download cycles with a 48 KiB file
matched byte for byte. All 42 concurrent pings returned. At logout,
IRIX counted 626 echo requests and 626 replies, with zero RX queue
drops, TX queue drops or TCP data retransmissions.

### USB interrupt status and Ierrs

On the same N64 at `4faa559`, the Mac sent 130 pings at each payload
size, 30 ms apart, with a two-second gap between runs. The IRIX UART
session sampled `/var/netstat -inq` during each run. Frame lengths
include the Ethernet header and exclude the FCS.

| ICMP payload (bytes) | Ethernet frame (bytes) | Replies | Increase in Ierrs |
| ---: | ---: | ---: | ---: |
| 18 | 60 | 130/130 | 0 |
| 22 | 64 | 130/130 | 0 |
| 24 | 66 | 130/130 | 0 |
| 86 | 128 | 130/130 | 0 |
| 470 | 512 | 130/130 | 5 |
| 1,472 | 1,514 | 130/130 | 7 |

Including background traffic, Mac `en11` sent 792 frames and received
781. IRIX `usbn0` counted 792 received and 781 sent. All 780 requests
reached ICMP. The RX queue recorded zero drops.

Six more downloads of `/var/netstat` with 42 concurrent pings added 84
input errors. All six copies matched and all 42 replies arrived. Twelve
32 KiB uploads followed by one readback added six input errors. The
readback matched. IRIX reported no mbuf allocation failures, TCP data
retransmissions or queue drops.

The [controller](usbecm.patch) reads `USB_INTS` at PI address
`0x1fe10098`. IP64 enables four sources in `USB_INTE` (mask
`0x00013010`). On N64cart firmware 1.13 the first 78 out-of-mask
samples all read `0x00980000`. The first and last retries returned
`0x00000010` (buffer completion). The high halfword matches the low
halfword of the PI address. The register trace does not establish
the electrical cause.

In `4faa559`, `n64usb_poll_controller` charged unhandled bits to
`usbn_input_error` and rearmed the IRQ. Replaying the observed pair
of values with an EP2 IN completion produced one input error on the
first poll and a successful transmission on the next. This explains
why `Ierrs` could rise during downloads without a missing frame.

Commit `921f5d3` added a temporary second read of `USB_INTS` when
any disabled bit was set. It counted retries in `n64_usb_int_retries`
and charged an input error only if both samples were invalid.

The diagnostic ROM counted retries and errors separately on the same
physical N64. Each row gives the change since the previous sample.

| Workload | USB_INTS retries | Echo replies | Increase in Ierrs |
| --- | ---: | ---: | ---: |
| Boot, FTP installation and readback of netstat | 14 | — | 0 |
| Six ICMP payload sizes above | 4 | 780/780 | 0 |
| Six downloads with concurrent ping | 60 | 42/42 | 0 |
| Seventeen downloads with concurrent ping | 128 | 300/300 | 0 |
| Twelve 32 KiB uploads and one readback | 3 | — | 0 |

All 209 retries returned valid status in 326,275 controller polls.
No `USB_BUFF_STATUS` retry, malformed frame, queue drop, mbuf allocation
failure or TCP data retransmission was recorded. All 23 downloads and
the upload readback matched the Mac copies.

After the N64cart firmware update (`hinv` reported 42,940 firmware
bytes, up from 42,444), the same diagnostic ROM recorded zero retries
in 324,422 polls over the same workload. Another 17 downloads with
300 concurrent pings and UART traffic brought the total to 519,353
polls with zero retries or input errors.

The current driver reads `USB_INTS` once per poll. A bit outside the
enabled mask invalidates the entire sample, including any apparent
reset or buffer completion. The driver records one input error and
rearms the cartridge interrupt. Pending USB events can then signal
another IRQ. PI timing is unchanged.

On the same N64 with the updated firmware and a single `USB_INTS` read,
`usbn0` started at 59 received packets and zero input errors. The last
sample showed 9,593 packets received and 13,700 sent. Both error counters
and both queue drop counters stayed at zero. All 1,422 pings returned,
including 642 during FTP downloads. All 40 downloads of the 356,956-byte
`netstat` binary matched the Mac copy. Twelve 32 KiB uploads completed
and the final readback matched. IRIX reported no TCP data retransmissions.

# Building IP64 EFS images on macOS

The [host rules](host.mk) build SGI's `mkfs_efs` and the required parts of `libefs` from the local IRIX 6.5.7m tree. Apple Clang, Git and Make are enough to format an image. The [IDO kernel build](../ido/README.md) has its own tool requirements. Run the commands below at the repository root.

## Prepare the input files once

Keep the original source tree in `orig/`. Supply the installed IRIX executables, libraries and configuration files separately. The tested userland is o32 IRIX 6.2 from the Indy. A compiler sysroot containing headers alone cannot supply it.

Use **one** of these options.

| Files on hand | Command |
|---|---|
| Saved network image | `make efs-import IMPORT_EFS=/path/to/net.efs` |
| Saved minimal image | `make efs-import-min IMPORT_EFS=/path/to/irix.efs` |
| Local copy of installed files with the original directory layout | `export IRIX_ROOT=/path/to/irix-root` |

The import targets read existing images. `efs-import` and `efs-import-min` default to `out/macos-efs/net.efs` and `out/macos-efs/irix.efs`. For saved Indy images at `out/net.efs` or `out/irix.efs`, run `make native-efs-import` or `make native-efs-import-min`. All four commands accept `IMPORT_EFS` and work offline.

The importer reads only the required files and creates a private, Git-ignored `irix-root/` outside `out/`. It refuses to replace an existing directory. Subsequent builds read this directory directly. Keep a private backup of these files.

For a manually prepared tree, copy `sbin/init` and the absolute regular-file inputs from [root.proto](../ip64/root.proto) under `IRIX_ROOT`. The [network variant](../tests/net-root.patch) also needs `etc/protocols`, `usr/etc/ifconfig` and `usr/etc/ping`. Keep the file contents intact. The prototype supplies ownership, modes and symbolic links. Make supplies `inittab`, `TIMEZONE` and the probe marker.

All bootable profiles also need the original o32 `sbin/sync`, `sbin/sleep`
and `sbin/uadmin`. Imports copy these files when present. When an older
tree lacks them, the host build extracts the three tools from `eoe.idb`
and `eoe.sw` under `$(INST_ROOT)/IRIX/irix62/1/dist`. The default
`INST_ROOT` is `/Volumes/Distr/IRIX/inst`. The native build uses the
installed files on the IRIX host.

The multiuser and development images require the
[console commands and libraries](commands.mk), the o32 `sbin/df` and
`usr/bin/du` binaries and the `ansi`, `dumb`, `vt100` and `xterm` entries
under `usr/share/lib/terminfo`. If this set is incomplete in `IRIX_ROOT`,
Make extracts it from the same IRIX 6.2 installation media. The
[monitor rules](../user/monitors.mk) build `hinv` and `top` from IRIX 6.5
sources for the IP64 inventory and the running kernel's procfs ABI.
`make netstat` builds the IRIX 6.5.7m utility as a static o32 binary.
All multiuser profiles install it as `/usr/etc/netstat` with mode 0755.
The development images use the shared IRIX 6.2 installer versions of
`hostname`, `logger` and `route` to fit the 32 MiB SDK profile.

Both builds apply [the initpkg patch](initpkg.patch) to private copies
of SGI's `halt`, `reboot` and `shutdown` scripts. The patch uses shell
prompts and `uname -n` on small images without message catalogs or
`hostname`. The scripts and `uadmin` have mode 0700. All profiles share
[run levels 0 and 6](inittab.power).

## Build

```sh
make mkfs_efs
make ido-probe
make rootfs
make net-rootfs
make -j6
```

All output below is relative to `out/macos-efs/`.

To check the size, free data space and remaining inodes of a clean EFS
image, run `out/macos-efs/efscat --space out/dev/sdk20l/irix.efs` from
the repository root. This reads the checked EFS superblock. Use
`usb-romfs list` separately to check available space on the cartridge.

| Target | Result |
|---|---|
| `mkfs_efs` | Host executables `mkfs_efs` and `efscat` |
| `ido-probe` | 1 MiB `probe.efs` with `/probe`, independent of installed binaries |
| `ido-rootfs` | 4 MiB `irix.efs` and a separate copy of `init` for the debugger |
| `net-rootfs` | 4 MiB `net.efs` for the USB Ethernet tests |
| `rootfs` or `multi-rootfs` | 13 MiB `multi.efs` with DHCP, [boot time synchronization](../ip64/console.md#time-synchronization), TV, UART and [Telnet logins](../ip64/console.md#telnet-login), [FTP](../ip64/console.md#ftp-file-transfers), [procfs and process tools](../ip64/console.md#processes) and the kernel ELF |
| `multi-cart-kit` | Matching ROM and EFS in `multi-cart/` with `SHA256SUMS` |
| `check-multi` | Compare the installed login files, tools and kernel against the build inputs |
| `all` (default) or `cart-kit` | `n64cart/irix.z64`, `n64cart/irix.efs` and `n64cart/SHA256SUMS` |

The first multiuser build fetches the [SGI Freeware NTP source archive](https://ftp.zx.net.nz/pub/archive/sgi-freeware/source/ntp/ntp-4.1.1b.tar.bz2).
For offline builds, place it at `out/ntp-4.1.1b.tar.bz2`. The
[ntpdate Makefile](../user/ntpdate/Makefile) verifies its SHA-256 before
extraction. The 4 MiB single-user images do not include this client.

The [multiuser kit](../ip64/console.md) stores its generated passwords in the private host file `accounts/passwords`. Keep that file on the workstation.

The default kit uses the multiuser root and the local IDO ROM. Set
[`initstate=s`](../ip64/bootenv.md#boot-mode) for single-user login on the
same image. Use `make ido-cart-kit` to stage the 4 MiB test root instead. Only the two files named `irix.z64` and `irix.efs` belong on the cartridge. The build never writes a device. The test root gives direct single-user shell access and mounts read-only. Keep the images private.

The native [IRIX targets](../README.md#minimal-userspace) still run `/sbin/mkfs_efs` on the Indy. The native kit shares the minimal prototype and geometry with `make ido-cart-kit`. Native images, archives and cartridge files have separate paths.

## USB networking

Run `make net-rootfs` and install `out/macos-efs/net.efs` as `irix.efs` in the root of N64cart ROMFS. The default kit already includes networking and authenticated logins. The network image fits in 4 MiB using sixteen groups of 511 blocks. The driver can index every sector directly.

The [userland Makefile](../user/Makefile) builds `route` and `proclaim` with IDO and the nonshared o32 startup objects and C library from the pinned 6.2 SDK. The unmodified 6.5.7m `route.c` also needs the matching IRIX headers and the original `sysctl.c`, `cap_acquire.c` and `cap_posix.c`. The [Proclaim patch](../user/proclaim.patch) applies only to a private copy. The native network target uses the installed route command and compiles the same patched Proclaim sources on IRIX.

Install the matching IP64 ROM with [writable /var](../README.md#writable-var).
Share the Mac's upstream connection to N64cart CDC ECM and connect USB before
launching the ROM. Keep the default
[`usbmode=device`](../ip64/bootenv.md#usb-mode) for this test.

Alternatively, boot with `usbmode=host` and a supported
[USB Ethernet adapter](../ip64/bootenv.md#usb-ethernet-adapters)
on a private LAN with DHCP. Both transports use the same interface name
and startup scripts.

The [network inittab](inittab.net) runs `/sbin/sh /etc/netstart dhcp`
during IRIX `sysinit`. Multiuser images run the same command after
`sysetup`. The [script](netstart) reads `if1name` from
[`/etc/config/netif.options`](netif.options) and checks the interface with
`ifconfig`. A missing file, an empty name or an absent interface skips
DHCP. Otherwise the script runs `/usr/etc/proclaim -e "$if1name"`.
The lease, renewals and expiry use that interface for the daemon's
lifetime. With DHCP-provided DNS and no option 42, the multiuser image
uses `NTP_SERVER` and `NTP_BACKUP` from the same file.

With the default `if1name=usbn0`, check the lease, resolver, default
route and external reachability at the shell.

```sh
cat /var/adm/proclaim.lease_info_ascii.usbn0
cat /etc/resolv.conf
/usr/etc/route -n get 1.1.1.1
/usr/etc/ping -n -c 3 1.1.1.1
/usr/etc/ping -n -c 3 one.one.one.one.
```

IRIX requires an IPv4 address before Ethernet can transmit, so Proclaim starts
an unnumbered interface with 0.0.0.0. It applies the DHCP address, mask and
first router through [netstart](netstart). During startup Proclaim ignores
`SIGHUP` from just before `fork()` until the child starts a new session.
This lets the parent exit first without the console hangup killing the
renewal process. The SGI daemon writes its binary
and ASCII lease caches under `/var/adm`. It renews by unicast at T1 and
rebroadcasts at T2 if necessary. Without server timers the defaults are
half and seven eighths of the lease. If no offer arrives at boot, it retries
in the background. A NAK or expiry clears the previous configuration and
starts discovery again. Changes last until reset.

`/etc/resolv.conf` points to `../var/resolv.conf`. Proclaim writes up to three
numeric servers from DHCP option 6 and atomically renames the file into
place. Renewals without option 6 retain the existing servers. The DHCP
image does not assume a particular Mac sharing subnet.

For a static test, build `make net-rootfs DHCP=0`. This [inittab](inittab.static)
copies [resolv.static](resolv.static) to RAM at boot and leaves the interface
unconfigured. Check the Mac's sharing address and choose an unused client
address. The example assumes 192.168.2.1/24. The example address is inside
the macOS DHCP pool, so use it only on an isolated link after checking leases.

```sh
/usr/etc/ifconfig usbn0 192.168.2.250 netmask 255.255.255.0 up
/usr/etc/route -n add default 192.168.2.1
```

### Hardware verification

On an 8 MiB N64 with USB connected at power-on, IP64 build `12230930`
mounted `/var` with a 128 KiB limit and two allocated pages. IRIX created
`utmp`, `utmpx`, `wtmp` and `wtmpx` under `/var/adm`. Files named `example`
in `/var` and `/var/adm` had distinct inodes (6 and 7) and retained distinct
contents on a second read.

Proclaim acquired `192.168.2.3/24` for 3600 seconds before the shell prompt.
The default route on `usbn0` and the resolver both used `192.168.2.1`.
The N64 received three replies each from the Mac, `1.1.1.1` and
`dns.google` (resolved to `8.8.8.8`). The Mac received all five replies
from the N64. The [ares tests](../ares/README.md#usb-network-test) cover
renewal, rebinding and a change of DNS server using shorter timers.

With the previous manual startup on an 8 MiB N64, Proclaim acquired
`192.168.2.3/24` for 3600 seconds. The Mac's DHCP lease table matched the
device MAC `02:64:00:00:00:10`. The router and DNS options both specified
`192.168.2.1`, which also matched the first server in `/etc/resolv.conf`.
`route -n get 1.1.1.1` confirmed the default route via that gateway on `usbn0`.

The console received all three replies from each of `1.1.1.1`,
`one.one.one.one.` (resolved to `1.0.0.1`) and `dns.google` (resolved to
`8.8.8.8`). Pings between the Mac and console passed in both directions.
The console also sent three 1472-byte ICMP payloads to the Mac without loss.

## Tests

```sh
make check-efs
make check-rootfs
make check-multi
make -j6 test
make ares-test
make ares-io
make ares-net
```

* `check-efs` uses only source files. It compares a complete probe against the SHA-256 of the Indy image at the same timestamp. It also tests the original SGI special-file prototype, indirect extents, nested and multi-block directories, reproducibility and error handling.
* `check-rootfs` requires the network inputs. It checks both image sizes, reads every installed file back and compares it with its source. It checks the init link and the generated configuration files.
* `check-multi` compares the installed kernel, accounts, startup files and utilities in the multiuser EFS with their build inputs. Run `make ares-multi` to check both logins and process control in the running system.
* `ares-commands` and `ares-sdk-commands` test the [console tools](../ip64/console.md#console-commands), including a password change on disposable EFS and a second login with the same EFS mounted read-only.
* `test-efs` boots the local kernel with the 1 MiB probe in QEMU and verifies `/probe`. It requires no installed IRIX files.
* `test-user` boots the 4 MiB minimal root in QEMU and checks the UART shell and PID 1 fault report. It needs only the [minimal inputs](#prepare-the-input-files-once).
* `test` builds the kernel and runs QEMU with fresh local EFS images. The [ares targets](../ares/README.md) build the IDO ROM, matching ELF and required EFS locally. `ares-test` and `ares-io` use the minimal root. `ares-net` uses the network root.

For a separate build with runtime checks, run `make check-rootfs OUT=out/efs-sanitize EFS_CFLAGS='-O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all'`.

## Host interface

```text
mkfs_efs [-q] [-R source-root] image blocks inodes heads sectors cgfsize cgalign ialign [proto]
efscat image /path
efscat --space image
```

The port supports the long-form regular-file interface used by IP64. The destination must be a new file. The tool sizes it in 512-byte blocks and removes incomplete output on errors. Device probing, mounting, recovery and raw disk writes remain native IRIX operations. Use trusted local prototypes. `-R` prefixes absolute regular-file inputs. Relative inputs resolve against the working directory. Symlink targets are stored literally.

The [patch](darwin.patch) applies under `out/macos-efs/src/`. The [disk conversion code](disk.c) encodes big-endian metadata, including the two 24-bit fields in each extent. Local Make targets set `SOURCE_DATE_EPOCH` to 946684800 by default. Override it with an IRIX o32 timestamp to change the image date. Direct invocation without this variable uses the wall clock and input file times. The host build zeroes unused link and indirect table space.

`efscat` reads clean, unpartitioned IP64 EFS images. By default it sends one regular file or the literal contents of one link to standard output. It does not follow symbolic links. With `--space` it reports the image file size and reads the free block and inode counts from the superblock. The importer takes destination paths from the local prototype and never executes files from the image.

# Nintendo 64 (IP64)

Use an Expansion Pak for **8 MiB of RDRAM**, an initialized N64cart
and a separate UART connection. The default image boots IRIX 6.5.7m
with a compact IRIX 6.2 userland. The [development images](dev/README.md)
also offer a source-built 6.5 userland. To [build and run `onetri` on the
N64](sdk/README.md), start with the IRIX 6.5 SDK kit.

## Build

Prepare the [host tools](ido/README.md#inputs) and [EFS inputs](efs/README.md#inputs).
Run from the repository root.

```sh
make -j6
make check-multi
kit=out/macos-efs/n64cart
name=irix
```

Use `make board` to link the kernel or `make rom` to package it without EFS.
When installing a new kernel, rebuild the kit so the ROM and the `/unix`
inside EFS match.

## Install on N64cart

For a first install, switch the N64 off and put the cartridge in USB ROMFS
mode. Use the same shell where you set `kit` and `name` above.
For the [6.5 SDK kit](sdk/README.md) use its directory and name instead.

```sh
cart="${N64CART:-$HOME/Work/N64/N64cart}/utils/usb-romfs"
(cd "$kit" && shasum -a 256 -c SHA256SUMS)
"$cart" list
```

Continue only if both checks pass, the files fit (allow 15 MiB for the
default kit) and neither name is in use. Back up existing files first,
especially a writable EFS. Upload the pair to the ROMFS root and compare
the copies read back from the cartridge.

```sh
(
    set -eu
    umask 077
    check=$(mktemp -d out/cart-check.XXXXXX)
    for ext in efs z64
    do
        file="$name.$ext"
        "$cart" push "$kit/$file" "$file"
        "$cart" pull "$file" "$check/$file"
        cmp "$kit/$file" "$check/$file"
    done
)
```

Leave `SHA256SUMS` on the host. Close USB ROMFS clients before booting.

## First boot

1. Open UART at **115200 8N1**, no local echo or flow control. Send CR for Enter.
2. Power on. Hold **B** to cancel autoboot if needed. In ROM Manager select
   `irix.z64`, leave cheats off and TV Mode on Auto, then press **A**.
   Empty SRAM selects `romfs://irix.efs`. For other images, set the
   [boot variables](ip64/bootenv.md) before launching.
3. At `IRIS console login:` use `user` or `root` and the initial password
   in `out/macos-efs/accounts/passwords` on the build host. Run `uname -a` and
   `df -k / /var`. Expect `IP64` and a separate RAM filesystem on `/var`.
4. Run `halt` as root. Wait for `IP64 halted` before switching off.
   `reboot` reloads the current ROM. RESET can leave a writable volume dirty.

If there is no `mlsetup` output, check UART, the Expansion Pak and the ROM.
For `romfs://irix.efs unavailable`, check the selected path and compare the
uploaded EFS with the host copy. For login or DHCP problems see
[consoles and networking](ip64/console.md).

## Storage and devices

* [Cartridge files](ip64/romfs.md) are accessible under `/romfs`.
  The EFS root starts read-only. `/var` and `/tmp` are volatile.
* [Service startup](ip64/console.md#service-startup) uses IRIX `chkconfig`
  for networking, DHCP, `inetd` and `syslogd`.
* [USB host mode](ip64/usb-storage.md) supports disks, hubs, HID and Ethernet
  adapters. The default USB role connects to a computer for Ethernet.
* [Audio](ip64/audio.md) uses the IRIX Audio Library on the 6.5 images.

## Code and tests

QEMU tests use `qemu-system-mips64`, `timeout` and the toolchain's
`mips64-elf-gdb`, falling back to `gdb-multiarch`. Set `GDB` to override
the debugger. The [test harness](Makefile) uses a Malta
machine with a VR5432. Use [ares](ares/README.md) for the N64 boot path.

| Command | Coverage |
| --- | --- |
| `make test-cart test-varcomp` | Host tests for cartridge I/O, video, input, USB, RAM disk and swap |
| `make test-efs` | Kernel and probe EFS without installed IRIX files |
| `make test-user` | PID 1 and the UART shell with the minimal EFS |
| `make -j6 test` | Host and QEMU suites. Logs are in `out/ido-62/out/test-*.log` |

The boot path starts in [entry.s](entry.s) and [early.c](early.c).
See [IP64.c](ip64/IP64.c) for board setup, [ip64/](ip64/) for drivers
and [common/](common/) for kernel code shared with IP63.

# IRIX 6.5.7m for N64 and HexyCore

Both ports use a big-endian o32 kernel and an EFS root filesystem.
Build from the repository root on Linux or macOS. The default target is IP64.

| Platform | Hardware | Start here |
| --- | --- | --- |
| IP64 | Nintendo 64, Expansion Pak (8 MiB), N64cart | [Install and boot](n64/README.md) |
| IP63 | HexyCore on Tang Primer 20K Dock, 128 MiB, microSD | [Сборка IP63](hexy/README.md) · [Загрузка с карты](hexy/TANG.md) |

## Build

Put the original IRIX 6.5.7m source tree in `orig/` and prepare the
[host toolchain](n64/ido/README.md#inputs). Use a separate `out/` per host
because it contains native executables. Both hosts use the same output paths,
including `out/macos-efs/`. Keep the SGI files and generated images private.

### IP64

Supply the [installed IRIX 6.2 files](n64/efs/README.md#inputs)
for its default 13 MiB multiuser image.

```sh
make -j6
make check-multi
```

Install `irix.z64` and `irix.efs` together from `out/macos-efs/n64cart/`.
For a system built from IRIX 6.5 sources without an installed 6.2 tree,
use [make rootfs65](n64/dev/README.md#irix-65).

### IP63

Place the HexyCore sources in `../pmax` or set `PMAX` to their directory. Prepare the
[full SDK inputs](n64/dev/USB.md#inputs). Build the SDK once, then rerun
`ip63-check-multi` after kernel changes.

```sh
make -j6 usb-rootfs65
make -j6 ip63-check-multi
```

`out/ip63/multi/root.efs` is the 1 GiB partition image for the Dock.
Use [RAM rescue](hexy/rescue/README.md) to update an existing EFS over
Ethernet. [Boot with `rootrw=1`](hexy/TANG.md#загрузка) for a writable root.
`make ip63` alone produces a small test image with a passwordless root account.

### Login

The first multiuser build saves the initial `root` and `user` passwords in
`out/macos-efs/accounts/passwords`. IP63 inherits the SDK accounts.
Keep this file private and use an isolated network because Telnet and FTP
send passwords in clear text.

### Clean build

**`make clean` deletes everything in `out/` and `build-indy/` for both ports.**
First move any passwords, SD card backups and installation media you need
to a private location outside these directories.

Run the command from the repository root on Linux or macOS. It also removes
Python caches in the root, `n64/` and `hexy/`. It leaves `orig/`, `irix-root/`
and external tools intact.

The next multiuser build generates new passwords. Make downloads IDO and
Open64 again as needed. For [ares](n64/ares/README.md), run `make ares-fetch`
again if you use `out/ares/`.

## Development

* [Build and check the kernel](n64/ido/README.md) or [build on an Indy](n64/native/README.md).
* Test IP64 in [QEMU](n64/README.md#code-and-tests) or [ares](n64/ares/README.md). Test [IP63 in Verilator](hexy/README.md#проверка-в-verilator).
* [Compile a program in IRIX](n64/dev/README.md#compile-in-irix) or [build and run the SDK demo `onetri` on the N64](n64/sdk/README.md).
* [Configure N64cart](n64/ip64/bootenv.md), [use USB storage](n64/ip64/usb-storage.md) or [diagnose the Dock](hexy/tang/README.md).

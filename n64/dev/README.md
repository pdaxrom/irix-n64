# IRIX development images

Choose an [image for your board](../../docs/images.md) and run the build
on Linux or macOS from the repository root. Each target produces
a development ROM and its matching EFS. Use `irix.efs` for hardware.
`test.efs` contains separate emulator accounts.

## IRIX 6.5

Start with the [host tools](../../docs/building.md). Use the standard IDO checkout in
`out/ido-static-recomp/`. The [old_ld build](irix65/startup.mk) needs
its source and object files. The first build fetches
[Open64 math sources](irix65/libm.mk) using Git sparse checkout.

The userland linker needs `elf32bsmip`. If the N64 linker lacks it,
Make builds GNU ld in `out/host/binutils/` from Ubuntu's `binutils-source`
package. On either host you can set `BINUTILS_ARCHIVE` to a local GNU
binutils source tarball or `IRIX_LD` to a compatible linker.

All three images use `out/irix-dev65.z64`. The [userland build](irix65/Makefile)
compiles the [o32 runtime linker](irix65/rld/), libraries and commands from source.
The standalone image needs no installation media. The default `make` packages
this image with its ROM under `out/macos-efs/n64cart/`.

| Command | EFS under `out/dev/` | Contents |
| --- | --- | --- |
| `make rootfs65` | `system-irix65/irix.efs`, 16 MiB | System, [disk utilities](../ip64/usb-storage.md) and [audio](../ip64/audio.md), no compiler |
| `make sdk-rootfs65` | `sdk20l-irix65/irix.efs`, 48 MiB | Adds IDO 7.1, headers and N64 SDK 2.0L |
| `make usb-rootfs65` | `usb-irix65/irix.efs`, 1 GiB | [Full SDK](../../docs/full-sdk.md) with C++, manuals, SDK demos and Kit 5.2 |

Use `make sdk-cart-kit65` for a [ready-to-upload pair](../sdk/README.md).
For a standalone system, [copy the ROM and EFS](../README.md#standalone-images).
For the full SDK, [install the IP64 ROM and USB root](USB.md) or
[build the IP63 microSD image](../../hexy/README.md#build-on-linux-and-macos).

## Check an image

Each check builds the corresponding installable image. Run one command
from the repository root with the same inputs and settings as the build.

| Image | Build | Build and check |
| --- | --- | --- |
| Standard system, 16 MiB | `make rootfs65` | `make check-rootfs65` |
| Cartridge SDK, 48 MiB | `make sdk-rootfs65` | `make check-sdk-rootfs65` |
| Full USB SDK, 1 GiB | `make usb-rootfs65` | `make check-usb-rootfs65` |

Every build verifies the o32 binaries, libraries and matching `/unix`.
The checks also compare the image size, accounts, startup files, service
settings, device links and system commands with the build inputs.
Both SDK checks read the installed headers, startup objects and libraries
from `irix.efs`, rebuild `netstat` and compare it byte for byte with the
installed program.

To package a kit in the same build, add [`cart-kit`](../README.md#build)
or [`sdk-cart-kit65`](../sdk/README.md#prepare-the-cartridge).
For the 4 MiB single-user images, use [`make check-rootfs`](../efs/README.md#build-and-inspect).

## Inputs

For the 48 MiB SDK, set `INST_ROOT` to the extracted distribution tree.
It defaults to `/Volumes/Distr/IRIX/inst`. The [installer rules](host.mk)
cache selected files in `out/dev/media/`.

| Source | Files used in the cartridge SDK |
| --- | --- |
| `IDO71_DIST` (default `$INST_ROOT/IRIX/irix62/devopts-7.1/dist`) | `c_dev`, `c_eoe`, `compiler_dev`, `compiler_eoe` with both `.idb` and `.sw`, plus `compiler_eoe.hdr` and the `dev` descriptor |
| `$INST_ROOT/n64/OS2.0L/dist` | `ultra.idb` and `ultra.dev` |
| `IPL3_COMPAT` | Defaults to `$LIBDRAGON/boot/bin/ipl3_compat.z64` |

The directory name `irix62` identifies the local archive layout.
Only the IDO 7.1 compiler products come from that directory for this kit.
The operating system, runtime linker, startup objects and libc come from
the 6.5 build. The [full SDK](../../docs/full-sdk.md#inputs) also uses
C++ packages, manuals and Kit 5.2.

`make sdk-rootfs` and `make dev-rootfs` are aliases for the 48 MiB
`make sdk-rootfs65` build.

## Compile in IRIX

Log in as root on a compiler image. Work under `/var` even with a read-only
root. This example builds a regular o32 IRIX program. For a bootable
Nintendo 64 ROM, use the [SDK instructions](../sdk/README.md).

```sh
PATH=/usr/bin:/usr/sbin:/usr/bsd:/sbin:/usr/lib
TMPDIR=/var
export PATH TMPDIR
mkdir /var/build
cd /var/build
cc -32 -mips2 -old_ld -O1 -o hello /sdk/hello.c
./hello
```

The [sample makefile](Makefile) also supports `make -f /sdk/Makefile echo`.
Save your work on writable EFS or [copy sources to ROMFS](../ip64/romfs.md)
before shutdown.

## Space and memory

* `SDK_ROOTFS_KB` changes the cartridge SDK image size. Use a multiple of
  4 KiB from 40960 to 130932. The default is 49152 KiB.
* `DEV_VAR_KB` limits the compressed RAM disk, 1024 KiB by default.
  Check both `df -k /var` and `df -i /var`. Enlarging EFS does not
  increase RAM disk space.
* `swap -l` shows logical swap. `ZRAM_KB` and `ZRAM_LIMIT_KB` set its
  capacity and RAM cap in KiB. Defaults are 2560 and 512. Use `ZRAM_KB=0` to disable compressed swap.

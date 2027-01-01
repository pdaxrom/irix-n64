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
The standalone image needs neither `irix-root/` nor installation media.

| Command | EFS under `out/dev/` | Contents |
| --- | --- | --- |
| `make rootfs65` | `system-irix65/irix.efs`, 16 MiB | System, [disk utilities](../ip64/usb-storage.md) and [audio](../ip64/audio.md), no compiler |
| `make sdk-rootfs65` | `sdk20l-irix65/irix.efs`, 48 MiB | Adds IDO 7.1, headers and N64 SDK 2.0L |
| `make usb-rootfs65` | `usb-irix65/irix.efs`, 1 GiB | [Full SDK](../../docs/full-sdk.md) with C++, manuals, SDK demos and Kit 5.2 |

Use `make sdk-cart-kit65` for a [ready-to-upload pair](../sdk/README.md).
For a standalone system, [copy the ROM and EFS](../README.md#standalone-images).
For the full SDK, [install the IP64 ROM and USB root](USB.md) or
[build the IP63 microSD image](../../hexy/README.md#build-on-linux-and-macos).

## Inputs

For compiler images, set `INST_ROOT` to the extracted distribution tree.
The default is `/Volumes/Distr/IRIX/inst`. The [installer rules](host.mk)
cache selected files in `out/dev/media/`. Use these paths below `INST_ROOT`.

| Path | Needed for |
| --- | --- |
| `IRIX/irix62/devopts-7.1/dist` | IDO 7.1 products `c_dev`, `compiler_dev`, `compiler_eoe`, `c_eoe` and `dev`, with IDBs, software and headers |
| `n64/OS2.0L/dist` | SDK 2.0L, `ultra.idb` and `ultra.dev` |
| `IRIX/irix62/1/dist` | 6.2 userland, `eoe.idb`, `eoe.sw`, `eoe.hdr`. 6.2 SDK also uses `c++_eoe` |
| `IRIX/irix62/devf` and `IRIX/irix62/devlibs` | MIPSpro compiler, headers and startup files |
| `IRIX/irix65x/mipspro-7.3/dist` | MIPSpro `c_fe` for IRIX 6.2. Override with `MIPSPRO73` |

SDK builds also read `$LIBDRAGON/boot/bin/ipl3_compat.z64`.
`LIBDRAGON` defaults to `$HOME/Work/N64/libdragon`. Set `IPL3_COMPAT`
to supply that file directly. The [full SDK](../../docs/full-sdk.md#inputs) has
additional inputs.

## IRIX 6.2

`make dev-rootfs` pairs `out/irix-dev.z64` with `out/dev/ido71/irix.efs`
(27 MiB). `make sdk-rootfs` adds SDK 2.0L in `out/dev/sdk20l/irix.efs`
(32 MiB). Both accept `COMPILER=mipspro73`. The corresponding directories
are `out/dev/mipspro73/` and `out/dev/sdk20l-mipspro73/`. Add
`MIPSPRO_LMUTIL=1` for the FLEXlm utilities from `license_eoe`.
The 6.5 profiles require IDO 7.1. For either 6.2 profile, follow the
[standalone installation instructions](../README.md#standalone-images).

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

* `SDK_ROOTFS_KB` changes the cartridge SDK image size. Use multiples of
  4 KiB from 40960 for 6.5 or 32768 for 6.2, up to 130932. With
  `MIPSPRO_LMUTIL=1` on 6.2, the minimum is 33024 and the default is
  33792. For example,
  `make sdk-rootfs SDK_ROOTFS_KB=49152` builds a 48 MiB 6.2 image.
* `DEV_VAR_KB` limits the compressed RAM disk, 1024 KiB by default.
  Check both `df -k /var` and `df -i /var`. Enlarging EFS does not
  increase RAM disk space.
* `swap -l` shows logical swap. `ZRAM_KB` and `ZRAM_LIMIT_KB` set its
  capacity and RAM cap in KiB. Defaults are 2560 and 512 for 6.5,
  1024 and 384 for 6.2. Use `ZRAM_KB=0` to disable compressed swap.

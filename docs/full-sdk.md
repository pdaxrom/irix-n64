# Full IRIX 6.5 SDK

The full SDK includes IDO 7.1, C++, manuals, `inst`, Nintendo 64 SDK 2.0L,
the SDK demos and Kit 5.2. Both [ports](../README.md) use this build.
For the smaller cartridge SDK, see [image selection](images.md#ip64).

## Inputs

Start with [host setup](building.md), the [6.5 userland prerequisites](../n64/dev/README.md#irix-65)
and [SDK media](../n64/dev/README.md#inputs). Use a case-sensitive
build directory for Kit 5.2. The filesystem serving `BSD_CMD` must also
distinguish case. The troff font tables `roff-lib/font/ftGI` and
`roff-lib/font/ftgi` contain different data.

In the SDK distribution include the `ultra` descriptor.
In [`IDO71_DIST`](../n64/dev/README.md#inputs) include
the descriptors and `.man` images for `c_dev`, `compiler_dev` and `compiler_eoe`
plus `c++_eoe.idb` and `c++_eoe.sw`.

| Make variable | Default input |
| --- | --- |
| `KIT_ISO` | `$INST_ROOT/ISOs/n64kit52.iso`, read with `isoinfo`. Set `KIT_ARCHIVE` to a local `n64kit52.tgz` to skip extraction |
| `BSD_CMD` | `/Volumes/Distr/IRIX/src/RISC_os-src/bsd_cmd` with roff tools and `roff-lib` |
| `EQNCHAR` | `/Volumes/Distr/IRIX/src/ultrix42-src/usr/pub/eqnchar` |
| `MIPSPRO73` | `$INST_ROOT/IRIX/irix65x/mipspro-7.3/dist` with `c++_fe.idb` and `c++_fe.sw` |
| `CXX_DEV_DIST` | `$INST_ROOT/IRIX/irix62/devf` with `c++_dev.idb`, `c++_dev.hdr` and `c++_dev.sw` |

If a network share returns the same data for both font names, export
the files from Git into a fresh directory on the build volume before
the first build. From the IRIX repository root, run

```sh
src=/Volumes/Distr/IRIX/src/RISC_os-src
mkdir -p out
stage=$(mktemp -d "$PWD/out/bsd-src.XXXXXX")
git -C "$src" archive HEAD bsd_cmd | tar -xf - -C "$stage"
export BSD_CMD="$stage/bsd_cmd"
```

Skip the `export BSD_CMD` line in the Linux example below when using
this staged copy. Repeat the export from Git after `make clean`.

## Build

Run `make -j6 usb-rootfs65` from the repository root on Linux or macOS.
For example, with the distribution mounted at `/mnt/IRIX` on Linux, run

```sh
export INST_ROOT=/mnt/IRIX/inst
export BSD_CMD=/mnt/IRIX/src/RISC_os-src/bsd_cmd
export EQNCHAR=/mnt/IRIX/src/ultrix42-src/usr/pub/eqnchar
make -j6 usb-rootfs65
```

Use `make -j6 check-usb-rootfs65` in place of the last command to build the
same 1 GiB image and [check its contents and headers](../n64/dev/README.md#check-an-image)
on the host. This works without a connected USB drive.

## Use the build on your board

| Platform | Files to use | Next step |
| --- | --- | --- |
| IP64 | `out/irix-dev65.z64` and the 1 GiB partition image `out/dev/usb-irix65/irix.efs` | [Install the ROM and USB root](../n64/dev/USB.md#install-on-usb) |
| IP63 | Keep the entire `out/dev/usb-irix65/` directory, including `irix.efs` and `root.proto` from the same build | [Build and check the IP63 image](../hexy/README.md#build-on-linux-and-macos) |

For IP63, run `make -j6 ip63-rootfs65` on the build host. It creates a new
image with the IP63 kernel and hardware-specific files. To compare the
result with the SDK as part of the build, run `make -j6 ip63-check-rootfs65`
instead.

Write `out/ip63/multi/root.efs` to the microSD partition. To change which services
start on either board, [set the flags when building the SDK](services.md#set-defaults-at-build-time).

## Build in the guest

For large projects put `TMPDIR` on writable EFS. Swap does not expand
`/var`. Run as `user` with a writable home directory. Check that the names
`scratch` and `autofill` are free so the build starts in a fresh directory.

```sh
cd "$HOME"
mkdir scratch
TMPDIR=$HOME/scratch
export TMPDIR
cp -r /usr/src/PR/demos/autofill .
cd autofill
PMAKE=-J1 make FINAL=1 NOMAKEMASK=1 default
cksum rom
```

This builds the SDK `rom` without the cartridge IPL3 step.
Use `makemask rom` for a single-file ROM. On IP64 you can also follow the
[cartridge examples](../n64/sdk/README.md#build-onetri-in-irix).
For C++ use `CC`. The o32 tools lack the template prelinker. On IP64,
large debug links may need
[dedicated swap](../n64/ip64/usb-storage.md#swap-and-removal).

## Packages and tools

* `man 1 cc` and `whatis ls` read the installed manuals.
* Use `inst -f /mnt/dist` to list packages. Preview a selection with
  `inst -n -f /mnt/dist c_dev.man.relnotes`. Omit `-n` to install on a
  writable root. Supply the descriptor, IDB and image together.
  [inst](../n64/dev/irix65/inst.c) skips scripts and dependency resolution and
  refuses to overwrite a different file. See the [inst manual](../n64/dev/irix65/inst.1m).
* Kit files are under `/usr/local/n64kit`. The [o32 NIFF tools](../n64/dev/irix65/niff.c)
  provide `checknb2`, `nt2nb` and `nvf2bin`. The n32 NIFF library is excluded.
* On the Mac, [`make ares-usb-full`](../n64/ares/README.md#usb) exercises
  IP64 on a simulated USB disk. In IRIX, [`/sdk/check-demos`](../n64/dev/irix65/check-demos)
  builds the SDK demos in a fresh writable directory.

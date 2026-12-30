# Full IRIX 6.5 SDK on USB

`make -j6 usb-rootfs65` builds `out/irix-dev65.z64` and a 1 GiB partition
image at `out/dev/usb-irix65/irix.efs`. The guest includes IDO 7.1, C++,
manuals, `inst`, SDK 2.0L and Kit 5.2. For [IP63](../../hexy/README.md),
keep the whole output directory including `root.proto` and return to the
IP63 build. The installation steps below apply to the N64.

## Inputs

Use the [6.5 SDK prerequisites](README.md#inputs) and a case-sensitive
build directory. Kit names differ only by case. In the SDK distribution
include the `ultra` descriptor. Under `IRIX/irix62/devopts-7.1/dist` include
the descriptors and `.man` images for `c_dev`, `compiler_dev` and `compiler_eoe`
plus `c++_eoe.idb` and `c++_eoe.sw`.

| Make variable | Default input |
| --- | --- |
| `KIT_ISO` | `$INST_ROOT/ISOs/n64kit52.iso`, read with `isoinfo`. Set `KIT_ARCHIVE` to a local `n64kit52.tgz` to skip extraction |
| `BSD_CMD` | `/Volumes/Distr/IRIX/src/RISC_os-src/bsd_cmd` with roff tools and `roff-lib` |
| `EQNCHAR` | `/Volumes/Distr/IRIX/src/ultrix42-src/usr/pub/eqnchar` |
| `MIPSPRO73` | `$INST_ROOT/IRIX/irix65x/mipspro-7.3/dist` with `c++_fe.idb` and `c++_fe.sw` |
| `IRIX62` | `$INST_ROOT/IRIX/irix62` with `devf/c++_dev.idb`, `.hdr` and `.sw` |

For example, with the distribution mounted at `/mnt/IRIX` on Linux, run

```sh
export INST_ROOT=/mnt/IRIX/inst
export BSD_CMD=/mnt/IRIX/src/RISC_os-src/bsd_cmd
export EQNCHAR=/mnt/IRIX/src/ultrix42-src/usr/pub/eqnchar
make -j6 usb-rootfs65
```

## Install on USB

Upload only `out/irix-dev65.z64` to [N64cart](../README.md#install-on-n64cart).
The EFS belongs on a dedicated USB partition of exactly 2,097,152 sectors
of 512 bytes. **Writing the image destroys existing data on that partition.**
Back up the drive. On the Mac, verify the partition with `diskutil list`
and `diskutil info`, then unmount it. Substitute the verified disk and
partition numbers for `N` and `M`. Never use the whole disk.

```sh
partition=/dev/rdiskNsM
image=out/dev/usb-irix65/irix.efs
sudo dd if="$image" of="$partition" bs=1m && sync &&
    sudo cmp "$image" "$partition"
```

After a successful comparison, eject the drive. Connect it using
[USB host wiring](../ip64/bootenv.md#usb-mode) and select the verified
[USB root partition](../ip64/usb-storage.md#booting-from-usb) in ROM Manager.
Start with `rootrw=0` and check `df -k /`. Keep the drive powered until
`IP64 halted`. Switch to `rootrw=1` for persistent builds.

## Build in the guest

For large projects use writable EFS for `TMPDIR`. Swap does not expand
`/var`. Run as `user` in a fresh directory.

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
Use `makemask rom` for a single-file ROM or follow the
[cartridge examples](../sdk/README.md). For C++ use `CC`. The o32 tools
lack the template prelinker. Large debug links may need
[dedicated swap](../ip64/usb-storage.md#swap-and-removal).

## Packages and tools

* `man 1 cc` and `whatis ls` read the installed manuals.
* Use `inst -f /mnt/dist` to list packages. Preview a selection with
  `inst -n -f /mnt/dist c_dev.man.relnotes`. Omit `-n` to install on a
  writable root. Supply the descriptor, IDB and image together.
  [inst](irix65/inst.c) skips scripts and dependency resolution and
  refuses to overwrite a different file.
* Kit files are under `/usr/local/n64kit`. The [o32 NIFF tools](irix65/niff.c)
  provide `checknb2`, `nt2nb` and `nvf2bin`. The n32 NIFF library is excluded.
* On the Mac, `make ares-usb-full` exercises the image on a simulated
  USB disk. In IRIX, [`/sdk/check-demos`](irix65/check-demos) builds the
  SDK demos in a fresh writable directory.

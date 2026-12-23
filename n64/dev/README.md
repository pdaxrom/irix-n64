# Native C development on IP64

This profile boots the IP64 IRIX 6.5.7m kernel with an IRIX 6.2 userland and
the SGI 7.1 development tools. The Mac builds the kernel and packages the
filesystem. All test programs are compiled, linked and executed inside IRIX
on the emulated VR4300 with 8 MiB of RDRAM.

## Inputs

Use the [macOS kernel prerequisites](../ido/README.md#inputs) and the
[headless ares setup](../ares/README.md#running-the-test). Run `make ares-fetch`
once if the pinned checkout is missing. The development images can be built
without `irix-root` or an Indy connection.

Set `INST_ROOT` to the directory containing the following extracted installation
media. The default is `/Volumes/Distr/IRIX/inst`.

| Relative directory | Files used |
| --- | --- |
| `IRIX/irix62/1/dist` | `eoe.idb`, `eoe.sw`, `eoe.hdr` |
| `IRIX/irix62/devopts-7.1/dist` | IDBs and selected images from `c_dev`, `compiler_dev`, `dev`, `compiler_eoe` and `c_eoe` |
| `n64/OS2.0L/dist` | SDK targets also read `ultra.idb` and `ultra.dev` |

The [host makefile](host.mk) caches installer files in `out/dev/media`.
The [reader](inst.c) selects named members in IDB order, checks the image
length, member names, uncompressed sizes and BSD checksums, and skips installer
actions. The 6.2 R4000 n32 runtime supports the SGI compiler launcher.
The C output uses the o32 ABI. Only a subset of the C headers and runtime
libraries is present. Keep the media, generated images and binaries local.

## Build from the repository root

| Command | Output or test |
| --- | --- |
| `make dev-rom` | `out/irix-dev.z64` and matching `out/irix-dev.elf` |
| `make dev-rootfs` | `out/dev/ido71/irix.efs`, 20 MiB |
| `make ares-dev` | Build both images and run the native IRIX tests |
| `make sdk-rootfs` | `out/dev/sdk20l/irix.efs`, 24 MiB including SDK 2.0L |
| `make ares-sdk` | Build the development kernel and SDK image, compile and test three ROMs |

Both EFS images boot into a trusted single-user UART shell. They omit the
multiuser accounts, network daemons, graphics tools and desktop. The stock
6.2 init may warn about the missing password entry and C shell before
starting `/bin/sh`. The root volume defaults to read-only. `/tmp` points to `/var`,
the existing sparse RAM-backed EFS volume. The development kernel sets
`DEV_VAR_KB=512` as a ceiling. Files in this volume disappear on reset.
The regular kernel still defaults to 128 KiB.

The kernel can boot either image by its [ROMFS path](../ip64/romfs.md).
Use `/romfs` to save individual outputs across boots. Use `halt` before
switching off the console or `reboot` to reload the ROM. Both follow
the [IRIX shutdown path](../ip64/romfs.md#shutdown-and-reset), including
when the development image is mounted with `rootrw=1`.

The [native makefile](Makefile) uses `cc -32 -mips2 -old_ld`. The n32 linker
ran out of logical swap on the initial test. The 7.1 o32 linker
(`old_ld` pointing to `uld`) completed the same link without swap.
The test builds and runs `hello.c` at `-O0`, `-O1` and `-O2`, checks CPU
identification and ABI sizes, then builds and runs the original
[IRIX echo source](../../orig/eoe/cmd/echo/echo.c).

To repeat the native IRIX test on either image, run `/sbin/sh /sdk/irix`.
For an individual build in the guest, use the following commands.

```sh
PATH=/usr/bin:/usr/sbin:/sbin:/usr/lib
TMPDIR=/var
export PATH TMPDIR
cd /var
make -f /sdk/Makefile OPT=-O1 hello
./hello
```

Each ares test leaves the UART transcript in `build.log` and the emulator
trace in `build.trace` beside its EFS image. The frontend samples the
kernel's free page count and allocated RAM disk pages every 65,536
instructions from the first prompt. The minimum free count includes the
effects of kernel allocations and the file cache. This measures free
memory across the entire machine. A short-lived peak can fall between samples.

## Nintendo 64 SDK 2.0L

The SDK profile needs the 4 KiB libdragon boot image at
`$(HOME)/Work/N64/libdragon/boot/bin/ipl3_compat.z64`. Set `IPL3_COMPAT` to
override this path. The [guest makefile](../sdk/Makefile) uses SGI C,
`old_ld -r`, `libultra_rom.a`, the SDK's `makerom` and `nld`. The guest
copies bytes 64 through 4095 of the libdragon image into each result with
`dd` so ares can start it through the retail PIF. The SDK header and program
payload are preserved.

The [SDK test script](../sdk/build) uses IRIX `swap -a -v 2048` on an empty
file. This permits 1 MiB of additional virtual reservations for `nld`.
`swap -l` reports zero physical swap blocks. Virtual swap cannot store pages
and larger builds can still exhaust physical RAM. This setting lasts until
reset and is only applied when running the SDK script. On this minimal
installation, `makerom` reports its 6.x fallback and a missing `showprods`
version query. Check the ROM boot tests to confirm successful output.

The test sends the binaries over the emulated UART with output processing
disabled. The host boots each captured image in a fresh ares process.

* `bars.z64` and `tiles.z64` exercise libultra VI modes. The test checks all
  76,800 pixels per image and saves PNG previews.
* `onetri.z64` uses the SDK demo sources, spec and F3DEX2 microcode.
  The headless test checks RSP/RDP progress and four alternating VI buffer
  addresses. It does not verify triangle pixels without a rasterizer.

Successful runs publish these files under `out/dev/sdk20l/`.

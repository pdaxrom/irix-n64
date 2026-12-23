# Native C development on IP64

This profile boots the IP64 IRIX 6.5.7m kernel with an IRIX 6.2 userland and
the SGI 7.1 development tools. The Mac builds the kernel and packages the
filesystem. All test programs are compiled, linked and executed inside IRIX
on the emulated VR4300 with 8 MiB of RDRAM.

## Inputs

Use the [macOS kernel prerequisites](../ido/README.md#inputs) and the
[headless ares setup](../ares/README.md#running-the-test). Run `make ares-fetch`
once if the pinned checkout is missing. The development images can be built
without `irix-root` or an Indy connection. They use the same
[ReBSD input drivers](../ip64/console.md#build-and-boot) and
[network tools](../efs/README.md#build) as the standard multiuser image.
The development kernel uses `sys/disk/ramcomp.c` and `ramcomp.h` from
the same ReBSD checkout. Set `REBSD` to override its location.

Set `INST_ROOT` to the directory containing the following extracted installation
media. The default is `/Volumes/Distr/IRIX/inst`.

| Relative directory | Files used |
| --- | --- |
| `IRIX/irix62/1/dist` | `eoe.idb`, `eoe.sw`, `eoe.hdr`. SDK builds also use `c++_eoe.idb` and `c++_eoe.sw`. |
| `IRIX/irix62/devopts-7.1/dist` | IDBs and selected images from `c_dev`, `compiler_dev`, `dev`, `compiler_eoe` and `c_eoe`. SDK builds also read the `dev` product descriptor. |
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
| `make dev-rootfs` | Development ROM and `out/dev/ido71/irix.efs`, 24 MiB |
| `make ares-dev` | Build both images and run the native IRIX tests |
| `make sdk-rootfs` | Development ROM and `out/dev/sdk20l/irix.efs`, 29 MiB including SDK 2.0L |
| `make ares-sdk` | Build the development kernel and SDK image, compile and test three ROMs |
| `make ares-sdk ARES_INITSTATE=s` | Compile and boot the same three ROMs from single-user mode |
| `make ares-sdk-initstate` | Check default, single-user and level 2 startup using one SDK filesystem |
| `make ares-sdk-multi` | Check concurrent logins and services with the SDK installed |

## Boot the same EFS in either mode

Keep `out/irix-dev.z64` with the EFS built by the same command. For
example, install them in ROMFS as `irix-sdk.z64` and `irix-sdk.efs` and set
`root=romfs://irix-sdk.efs` for that ROM in the [SRAM environment](../ip64/bootenv.md).
Use SRAM 1 Mbit. The image includes the matching kernel ELF at `/unix`.
Allow about 31 MiB for the SDK pair and additional space for saves and
the ROMs you plan to build.

The standard and development profiles share the same accounts. Keep the
host file `out/macos-efs/accounts/passwords` private. Boot with
`initstate=2` or omit the setting to start normal services and log in on
UART or TV. Keep the network private because Telnet sends passwords in
clear text. For a maintenance shell with more free memory, set
`initstate=s` and enter the root password on UART.

The root volume defaults to read-only. The EFS file on flash is
uncompressed. `/tmp` points to `/var`, a separate sparse EFS in RAM with
a `DEV_VAR_KB=512` ceiling. The [RAM disk](../README.md#writable-var)
compresses its data blocks by default in the development kernel. Use
`make sdk-rootfs VAR_COMPRESS=0` to disable this. Files in RAM disappear
on reset. The standard kernel defaults to 128 KiB without compression.

Both development images include the IRIX `swap` utility. The development
kernel enables [compressed swap](../README.md#compressed-swap) by default
with 1 MiB of logical space and a 384 KiB limit on dynamically allocated
page storage. Check `swap -l` for `/hw/disk/zram` and 2048 logical blocks.
Use `make dev-rootfs ZRAM_KB=0` or `make sdk-rootfs ZRAM_KB=0` to disable it.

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

The ares tests use `test.efs` with separate credentials. They leave the
private `irix.efs` unchanged. Each compilation test leaves its UART transcript in `build.log` and the emulator
trace in `build.trace` beside its EFS image. The frontend samples the
kernel's free page count and allocated RAM disk pages every 65,536
instructions from the first prompt. The minimum free count includes the
effects of kernel allocations and the file cache. This measures free
memory across the entire machine. A short-lived peak can fall between samples.
The maximum backing size counts the pages held by the RAM disk. Its block
map, codec and workspace are part of the kernel. The two extrema can occur
at different times.

## Nintendo 64 SDK 2.0L

The SDK profile needs the 4 KiB libdragon boot image at
`$(HOME)/Work/N64/libdragon/boot/bin/ipl3_compat.z64`. Set `IPL3_COMPAT` to
override this path. The [guest makefile](../sdk/Makefile) uses SGI C,
`old_ld -r`, `libultra_rom.a`, the SDK's `makerom` and `nld`. The guest
copies bytes 64 through 4095 of the libdragon image into each result with
`dd` so ares can start it through the retail PIF. The SDK header and program
payload are preserved.

The linker `nld` reserves more address space than it uses. The default
swap device covers the extra reservation. When booted without that device,
the [SDK test script](../sdk/build) falls back to `swap -a -v 2048` on an
empty file. This allows 1 MiB of virtual reservations until reset.
The empty file cannot store pages.

`makerom` checks the installed development tools with
`/usr/sbin/showprods -D 1 dev`. The SDK image includes the IRIX 6.2
`showprods`, `libinst.so` and `libC.so.1`. The [host reader](product.c)
uses the SGI v8 product descriptor to register `dev.sw.lib`, which supplies
`crt1.o` and `crtn.o`. It preserves the media version and uses the EFS build
time as the installation date. This minimal catalog covers just that branch
of the development system. It does not track individual files or other products.

At boot, [init](../sdk/inittab) links `/var/inst` to `/usr/lib/inst` on
the root volume in both modes. Run `showprods -n dev` to see the numeric
version. The ares test requires the same query as `makerom` to report
Development System 7.1.

SDK 2.0L's `makerom` also compares the complete output of `/sbin/uname -r`
against `5.3`, `6.2`, `6.3` and `6.4`. Both `6.5` and `6.5-IP64_O32`
trigger its "Trying 6.x" message. The tool then follows the same code
path as for the recognized 6.x releases.

For an interactive SDK build as root after a fresh boot, run the following
commands. The conditional adds the virtual reservation only on kernels
without compressed swap.

```sh
cd /var
PATH=/usr/bin:/usr/sbin:/sbin:/usr/lib
ROOT=
TOOLROOT=
TMPDIR=/var
export PATH ROOT TOOLROOT TMPDIR
if test ! -b /hw/disk/zram && test ! -f /var/vswap; then
    : > /var/vswap
    swap -a -v 2048 /var/vswap
fi
make -f /sdk/N64.mk onetri.z64
```

Save the ROM under a fresh filename on `/romfs` before running
`make -f /sdk/N64.mk clean`. Use the makefile directly on a terminal.
The automated test sends the binaries over the emulated UART with output processing
disabled. The host boots each captured image in a fresh ares process.

* `bars.z64` and `tiles.z64` exercise libultra VI modes. The test checks all
  76,800 pixels per image and saves PNG previews.
* `onetri.z64` uses the SDK demo sources, spec and F3DEX2 microcode.
  The headless test checks RSP/RDP progress and four alternating VI buffer
  addresses. It does not verify triangle pixels without a rasterizer.

Successful runs publish these files under `out/dev/sdk20l/`.

On a physical 8 MiB N64 the earlier 28 MiB image booted at level 2 with USB
Ethernet and a compressed 512 KiB RAM disk. The console built and ran
`hello` at all three optimization levels and built and ran IRIX `echo`.
All three SDK ROMs transferred over UART matched the earlier single-user
hardware builds byte for byte. Those earlier ROMs ran on the console.
The multiuser run also verified concurrent UART and Telnet shells with
a separate TV login prompt.

### Compressed swap test

`make ares-zram` builds a separate test image under `out/dev/zram/`.
The [guest script](../tests/zram) uses IDO 7.1 to compile and run a
[4.5 MiB memory test](../tests/zram.c) in multiuser mode. It fills 1152
pages, checks every word while writing a second pattern, checks the
second pattern and frees the allocation. The host requires successful
page-out, readback and slot release with no swap I/O errors.

Inspect `build.log` for the guest's `swap -l` listings and `build.trace`
for the kernel counters. `peak` includes temporarily reserved pages.
`full` counts reservations refused at the configured RAM cap.
`deferred` counts nonblocking allocation failures. Both occur before
IRIX assigns a slot. The final slot count can include other processes.
To exercise the cap separately from RAM disk compression, run
`make ares-zram ZRAM_LIMIT_KB=192 VAR_COMPRESS=0`. Rebuild the desired
development image afterwards to restore the default kernel settings.

The following runs used 8 MiB of RDRAM and the same 1 MiB logical device.
Both completed all three passes without a data mismatch or swap I/O error.

| RAM cap | RAM disk compression | Peak occupied slots | Peak swap backing | Swap backing at exit | Reservations refused at cap |
| ---: | --- | ---: | ---: | ---: | ---: |
| 384 KiB | On | 256 | 240 KiB | 60 KiB | 0 |
| 192 KiB | Off | 219 | 192 KiB | 60 KiB | 70 |

The test deliberately uses compressible data and drove the sampled free
page count to zero. The two peaks are independent. At the default settings,
the kernel code and static data for swap added about 16 KiB compared with
the same development configuration built with `ZRAM_KB=0`.

### SDK build memory on 8 MiB

With the default compressed swap device, a multiuser `make ares-sdk`
run wrote 53 pages, read 14 and released 43 slots. Swap backing peaked
at 104 KiB and fell to 20 KiB by the end of the test. The RAM disk
peaked at 196 KiB. The minimum sampled free RAM was 84 KiB. All three
ROMs matched the earlier physical builds byte for byte. Paging depends
on memory pressure and can vary between runs.

Before compressed swap was added, the 29 MiB image with `showprods` passed
both ares runs with the default compressed RAM disk. All three ROMs matched
the physical builds byte for byte. The single-user run reached 716 KiB
minimum free RAM and 200 KiB peak RAM disk backing. The multiuser run
reached 232 KiB and 220 KiB, respectively.

The table below compares compression settings on the earlier 28 MiB image.
These runs built all three demos with UART interrupts, USB enabled,
320×240 RGBA16 output and a 512 KiB RAM disk. Use `make ares-sdk` with
`VAR_COMPRESS=0` or `VAR_COMPRESS=1`. Add `ARES_INITSTATE=s` for the
single-user runs. Each ROM matched across all four runs and the earlier
physical build.

| Mode | RAM disk compression | Peak RAM disk backing | Minimum free RAM |
| --- | --- | ---: | ---: |
| Single-user | Off | 284 KiB | 708 KiB |
| Single-user | On | 196 KiB | 712 KiB |
| Multiuser | Off | 292 KiB | 216 KiB |
| Multiuser | On | 200 KiB | 236 KiB |

The compressed configuration occupied four additional kernel pages
(16 KiB) at boot. The savings are workload dependent. Use single-user
mode for builds that need more headroom.

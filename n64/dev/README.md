# Native C development on IP64

The default profile boots the IP64 IRIX 6.5.7m kernel with an IRIX 6.2 userland and
SGI IDO 7.1 or MIPSpro 7.30. The Mac builds the kernel and packages the
filesystem. Run the compiler inside IRIX on a physical 8 MiB N64 or in ares.
For shell commands and a sample project, see [Using the N64 SDK on IRIX](../sdk/README.md).

The [IRIX 6.5 source build](#irix-65-source-build) provides a standalone
multiuser system and an optional IDO 7.1 and SDK 2.0L image.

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
| `IRIX/irix62/1/dist` | IRIX 6.2 profiles only. `eoe.idb`, `eoe.sw`, `eoe.hdr`. The 6.2 SDK builds also use `c++_eoe.idb` and `c++_eoe.sw`. |
| `IRIX/irix62/devopts-7.1/dist` | IDO only. IDBs and selected images from `c_dev`, `compiler_dev`, `dev`, `compiler_eoe` and `c_eoe`. SDK builds also read the `dev` product descriptor. |
| `IRIX/irix62/devf` | MIPSpro uses IDBs and software images for `c_dev`, `compiler_dev` and `compiler_eoe`, plus `compiler_dev.hdr` and `compiler_eoe.sw32`. Optional FLEXlm utilities require `license_eoe.idb` and `license_eoe.sw`. The full USB profile reads `c++_dev` here. |
| `IRIX/irix62/devlibs` | MIPSpro only. `dev.idb` and `dev.sw` supply the IRIX startup objects. SDK builds also read `dev`. |
| `IRIX/irix65x/mipspro-7.3/dist` | MIPSpro uses `c_fe.idb` and `c_fe.sw` from the IRIX 6.2 distribution. Full USB uses `c++_fe.idb` and `c++_fe.sw`. Set `MIPSPRO73` to override this directory. Avoid `dist6.5`. |
| `n64/OS2.0L/dist` | SDK targets also read `ultra.idb` and `ultra.dev` |

The [host makefile](host.mk) caches installer files in `out/dev/media`.
The [reader](inst.c) selects named members in IDB order, checks the image
length, member names, uncompressed sizes and BSD checksums, and skips installer
actions. The 6.2 profiles use the R4000 n32 runtime for the SGI compiler
launcher. The 6.5 profile runs entirely on o32.
The C output uses the o32 ABI. Only a subset of the C headers and runtime
libraries is present. Keep the media, generated images and binaries local.

## Build from the repository root

| Command | Output or test |
| --- | --- |
| `make dev-rom` | `out/irix-dev.z64` and matching `out/irix-dev.elf` |
| `make dev-rootfs` | Development ROM and `out/dev/ido71/irix.efs`, 27 MiB |
| `make ares-dev` | Build both images and run the native IRIX tests |
| `make sdk-rootfs` | Development ROM and `out/dev/sdk20l/irix.efs` including SDK 2.0L, 32 MiB by default |
| `make ares-sdk` | Build the development kernel and SDK image, compile and test three ROMs |
| `make ares-sdk ARES_INITSTATE=s` | Compile and boot the same three ROMs from single-user mode |
| `make ares-sdk-initstate` | Check default, single-user and level 2 startup using one SDK filesystem |
| `make ares-sdk-multi` | Check concurrent logins and services with the SDK installed |

## IRIX 6.5 source build

Both images boot with `out/irix-dev65.z64` and contain the matching
`/unix`. Run the commands from the repository root on macOS with
`byacc`, `flex`, `ed` and `gm4` on PATH. The Mac build uses the recompiled
IDO tools, the 6.5 header archive and Git with sparse checkout support
to fetch the Open64 math sources.

| Target | EFS | Guest contents |
| --- | --- | --- |
| `make rootfs65` | `out/dev/system-irix65/irix.efs` | 16 MiB, 109 o32 ELF files. The kernel, IP64 runtime linker, nine shared libraries and 98 commands all come from source. |
| `make sdk-rootfs65` | `out/dev/sdk20l-irix65/irix.efs` | 48 MiB by default, 137 o32 ELF files. Adds IDO 7.1, SDK 2.0L, development headers, startup objects and the IP64 `showprods`. |
| `make usb-rootfs65` | `out/dev/usb-irix65/irix.efs` | [1 GiB USB partition](USB.md) with expanded headers, manuals, `inst`, IDO 7.1, C++, SDK 2.0L and Kit 5.2. Test with `make ares-usb-full`. |

The standalone image requires no IRIX installation media. The guest
contains no compiler, SDK or product database. `make ares-rootfs65` runs
the console tests on a disposable writable copy, then verifies login
after a read-only restart. Both SDK profiles need the devopts 7.1
and OS2.0L [installation media](#inputs).

```sh
make -j6 rootfs65
make ares-rootfs65
make -j6 sdk-rootfs65
make ares-dev65
make ares-sdk65
make ares-sdk65 ARES_ROOTRW=1
make ares-libm65
make sdk-cart-kit65
make ares-sdk-commands IRIX65=1
make ares-sdk-ftp IRIX65=1
make ares-sdk-initstate IRIX65=1
make -j4 ares-sdk-volumes IRIX65=1
make -j6 ares-usbroot
make ares-sdk-multi IRIX65=1 ARES_VIDEO=320x240 ARES_DEPTH=16
```

The targets ending in `65` select `IRIX65=1` automatically.
Both images include [IP64 libaudio](../ip64/audio.md) and the console
[`mixer`](../ip64/audio.md#mixer) built from source. Up to four playback
ports share the AI clock, each with independent stereo gain and mute.
The SDK also installs the public headers and `/sdk/altone.c`.
Run `make ares-audio` to add the SGI examples to a separate image,
`out/audio/test.efs`, and verify the sample stream at the emulated DAC.

Both source-built 6.5 images include the [USB disk utilities](../ip64/usb-storage.md#disk-utilities).
With `usbmode=host`, use `fdisk -l /hw/rdisk/usb0` to list an attached
drive. Partition editing and filesystem creation require an idle drive.
Use [efscopy](../ip64/usb-storage.md#booting-from-usb) to transfer either
read-only cartridge image to a larger, empty EFS partition. The
[USB root test](../ares/README.md#usb-root-test) exercises the SDK build.

By default, the native compilation tests mount the root read-only.
Pass `ARES_ROOTRW=1` to `ares-dev65`, `ares-sdk65` or `ares-libm65`
to exercise the cartridge's `rootrw=1` setting. Each test boots a
temporary flash image, checks for a read-write mount and waits for
`IP64 halted` after the build. It then extracts EFS and verifies the
superblock checksum and clean flag. Writes stay in the temporary image.
The SDK image accepts `SDK_ROOTFS_KB` starting at 40960. The ares tests use a separate
`test.efs` with disposable credentials. Only install `irix.efs` on the
cartridge. Both targets read back the finished EFS and verify its contents
against the build outputs. To repeat this check separately,
run the following command.

```sh
make -f n64/dev/irix65/Makefile verify SYSTEM_ONLY=1 \
    EFS=out/dev/system-irix65/irix.efs EFSCAT=out/macos-efs/efscat \
    KERNEL=out/irix-dev65.unix
make -f n64/dev/irix65/Makefile verify \
    EFS=out/dev/sdk20l-irix65/irix.efs EFSCAT=out/macos-efs/efscat \
    KERNEL=out/irix-dev65.unix
```

### Where the files come from

* [The IDO build](irix65/Makefile) compiles 77 o32 programs, including
  `init`, `sh`, `make`, `pmake`, `df`, `swap`, `ifconfig`, `ping`, `ftp`, `ftpd`,
  `csh`, `ex` (also `vi` and `view`), `more`, `nawk`, `passwd`, `tput`,
  `mixer` and `gzip`. The [IP64 utility build](../user/Makefile) compiles 22 more
  in `out/dev/irix65/ip64-user`. Both groups use the [same link
  rule](irix65/link.mk), rebuilt 6.5 startup files and shared o32 libc.
  The 6.5 profile has no dependency on the 6.2 nonshared runtime.
  `login` and `su` also use the rebuilt `libcrypt` and `libgen`.
  `top`, `netstat` and `telnetd` use the rebuilt `libcurses`.
  The EFS check compares all 99 commands with the build outputs
  and checks the interpreter on the 22 IP64 utilities.
* [libc](irix65/libc.mk) and [the startup objects](irix65/startup.mk)
  come from `orig/irix/lib/libc`. The [other o32 libraries](irix65/libraries.mk)
  come from `orig/eoe/lib` and include `libgen`, `libw`, `libmalloc`,
  `libcrypt`, `libdisk` and `libcurses`. The host builds SGI's
  [tic](irix65/terminfo.mk) and compiles the `ansi`, `dumb`, `vt100`
  and `xterm` entries from the original terminfo sources.
* The [math library](#o32-math-library) and [Audio Library](irix65/libaudio)
  bring the total to nine shared libraries built from source.
  The image check compares the programs,
  libraries, math headers and tests, `crt1.o`, `crtn.o`, terminal entries,
  `/unix`, `/lib/rld`, IDO tools and `libexc.so` with the build outputs
  and installation packages.
  It also checks that o32 libc fits below the fixed address of `/lib/rld`.

### IP64 runtime linker

Both 6.5 images use [the IP64 o32 runtime linker](irix65/rld/rld.c).
The kernel maps the executable and its interpreter, `libc.so.1`.
SGI's `__exec_rld` passes the original stack and auxiliary vector to
[`/lib/rld`](irix65/rld/entry.s). The linker uses the original
`irix/lib/libc/src/rld/elfmap.c` and `SGI_ELFMAP` for additional libraries.
It binds the MIPS global offset tables, adjusts `R_MIPS_REL32`
relocations, runs initializers and transfers control to the program.
For example, IDO's `cfe` declares `errno` as a common symbol.
The linker resolves it to libc's storage before the first call.

This loader targets the fixed, non-overlapping o32 library addresses
in these images. It accepts up to 16 objects including the executable,
searches `/lib` and `/usr/lib` by soname and binds symbols at startup.
It does not implement arbitrary DSO placement, `dlopen`, `LD_LIBRARY_PATH`,
or the full SGI debugger and threading interfaces. A call into an
unavailable SCSI backend of `libdisk` terminates the caller. The
IP64 commands only use its filesystem interfaces.

The system runs without `nsd`. After a local hosts file miss, the
[host lookup routines](irix65/libc-hosts.patch) call SGI's
[BIND backend](irix65/libc-bind.patch) in `net/gethostnam.c` for IPv4
addresses and reverse lookups. This path serves `gethostbyname` and
`gethostbyaddr`, including the XPG4 address lookup. The reentrant
`_r` interfaces retain the original 6.5 name service and local file
behavior. Proclaim writes the DHCP nameservers to `/var/resolv.conf`.

### o32 compiler and object tools

All three 6.5 images include the IRIX [pmake build](irix65/pmake.mk)
and its `smake` entry point in `/usr/sbin`. The original `/sbin/make`
uses the first line of each makefile to select an alternate make.
For `#!smake` files, keep `/usr/sbin` on `PATH`. If `smake` cannot
be found, the System V parser can report a syntax error at the first
`+=` assignment. The SGI rules in `/usr/include/make` default to MIPS II
o32 on IP64. The two SDK images also include Nintendo's `PRdefs`.

The [6.5 image rules](irix65/stage.mk) select unmodified binaries from
the IDO 7.1 disc. They omit `driverwrap`, the n32 linker and object tools,
`/lib32` and `/usr/lib32`. Programs that require n32 cannot run on this
image. The 6.2 IDO and MIPSpro profiles retain their original launchers.

| Command | Installed o32 implementation |
| --- | --- |
| `cc`, `as` | `/usr/lib/driver` selects the operation from the command name. |
| `ld`, `/usr/lib/old_ld` | Both invoke `/usr/lib/uld`. Full USB filters incompatible C++ diagnostic flags through [cxxld](irix65/cxxld.c) for `ld`. |
| `ar`, `nm`, `size`, `strip` | `/usr/lib/coff/` from `compiler_dev.sw.util`. These SGI tools handle o32 ELF objects. |

Run `make ares-dev65` to check the headers and boot the SDK image.
The guest runs `/sbin/sh /sdk/irix` to build and run `hello` at `-O0`,
`-O1` and `-O2`, then compiles and runs the SGI `echo` source from
`orig/eoe/cmd/echo/echo.c`. The SDK script also links [altone](irix65/altone.c)
with `-laudio -lm` and plays a one-second tone. The test then builds and runs `hello` at
`-O3` and checks the verbose trace for `ujoin`, `usplit`, `umerge` and
`uopt`. The log is
`out/dev/sdk20l-irix65/irix.log`. The host still configures and links the
kernel, packages the boot ROM and creates the EFS image.

The image check reads the installed links and runs
`out/macos-efs/efscat --check-o32` on the finished EFS. It checks MIPS
ELF headers on regular files and inside static archives, including shared
libraries and startup objects. ELF class alone cannot distinguish n32 from o32, so it also
checks `EF_MIPS_ABI2`. The build checks the members of
`/usr/lib/libultra_rom.a` separately with the cross-toolchain's `readelf`.

### o32 math library

The [libm build](irix65/libm.mk) fetches only
[`osprey/libm` from Open64](https://github.com/open64-compiler/open64/tree/a3561b48d1e3de218a0857659762b6570706a75d/osprey/libm)
into `out/open64-libm`. IDO 7.1 compiles 52 common and MIPS source files
for o32 MIPS II on the Mac. The build uses the SGI constants from
`orig/irix/lib/libtoolroot/src/libm_vals.s` and links against the rebuilt
6.5 libc. The resulting `/usr/lib/libm.so` keeps the MIPS symbol table
required by the native IDO linker.

The rebuilt file occupies 168,292 bytes, compared with 97,364 bytes for
the Foundation o32 binary. Its ELF load segments span 100 KiB of shared
read-only code and data and 4 KiB of writable data. IRIX faults pages in
on demand. File size alone does not measure resident memory.

The [compatibility routines](irix65/libm-compat.c) supply missing scalar
functions, rounding, legacy error handlers and complex absolute values.
[MIPS assembly](irix65/libm-o32.s) handles the FPU control register and
the two-register complex return convention for `cis` and `cis_`.
Every link compares names, symbol types and bindings with the
[190 public exports](irix65/libm.abi) of the Foundation o32 library.
The reference library's four hidden symbols are private. The guest uses
the 6.5 math headers because the devopts header hides the double return
type of `remainder` from the o32 compiler.

Run `make ares-libm65` on the Mac or `/sbin/sh /sdk/checkmath` in IRIX.
The [script](irix65/checkmath) checks `nawk` first, then compiles and
runs [the C tests](irix65/checkmath.c) with a [register-level check](irix65/checkcis.s)
in a temporary directory under `/var`. It assembles the helper with
`as`, creates an archive with `ar`, checks it with `nm`, examines the
object with `size`, then links the C test against the archive with
`cc -32 -mips2 -O0 -o checkmath /sdk/checkmath.c libcis.a -lm`.
It runs the executable after `strip` removes the debugging information.
See `out/dev/sdk20l-irix65/libm.log` and `libm.trace` for the guest output
and memory measurements.

Both the original Foundation math library and the rebuilt library passed
all 144 checks in ares. With IDO's `libexc.so` the native build and tests
completed without swap writes on the emulated 8 MiB N64. The lowest
sampled free memory with the IP64 runtime linker was 240 KiB in multiuser mode.
The tests compare the bits of signed zero for `ceil`, `floor`, `trunc`
and their float variants. They exercise `rint` in all four rounding modes.
For example, SGI o32 returns positive zero for `ceil(-0.25)` and preserves
negative zero for `rint(-0.0)`. These checks cover selected inputs and
calling conventions. They do not establish bitwise equality for all inputs.

### Binary inputs in the optional SDK image

| Source | Files and purpose |
| --- | --- |
| devopts 7.1 | Native compiler passes, headers and product metadata. The o32 assemblers `as0` and `as1` use `/usr/lib/libexc.so` from `c_eoe.sw.lib` on this disc. |
| OS2.0L | Nintendo tools, headers, libraries, microcode and demos. |

The pinned 6.5 development archive supplies missing headers. The build
uses a private copy of the recompiled SGI linker for shared libraries
and startup objects. Preserve their MIPS symbolic tables for the guest
`old_ld`. The [startup rule](irix65/crtinit.c) reconciles the ECOFF
storage class for `__istart` with its ELF `.init` section before linking.
The libc link uses SGI's `-rdata_shared` to keep read-only constants out
of each process's writable swap reservation.

All generated parsers, message headers and patched sources live under
`out/dev/irix65`. The [console defaults](irix65/ioctl.syscon) include both
speed fields expected by 6.5 `init` so it can read them on a read-only EFS.
The [swap patch](irix65/swap.patch) keeps the block count passed to
`printf` at 64 bits when building the n32 source for o32.

### Native programming interfaces

The [header set](irix65/headers.mk) includes terminal, socket, IPC,
procfs, network statistics and IP64 device interfaces under
`/usr/include`. The 48 MiB image has 392 regular `.h` files, including
153 under `sys/` and 68 from the Nintendo SDK. The selection omits some
interfaces, including the top-level `pthread.h` and `stdint.h`.

`make check-sdk-headers65` extracts headers, startup objects, libc and
libcurses from the generated EFS. On the Mac it builds the IP64 version
of `netstat` with the recompiled IDO tools and `-nostdinc`, then compares
the result byte for byte with `/usr/etc/netstat`. This checks the headers
used by that command. Use the normal include path in the guest. The
[example](irix65/inspect.c) reads PID 1 through `PIOCPSINFO` and calls
`sysmp(MP_SAGET, MPSA_TCPIPSTATS, ...)`. Run it as root in the guest.

```sh
cd /var
TMPDIR=/var
export TMPDIR
cc -32 -mips2 -O0 -o inspect /sdk/inspect.c -lcurses
./inspect
```

The SDK test compiles and runs this example before building the three ROMs.
The native example uses the default o32 linker `uld`. The SDK's
`makerom` invokes `/usr/lib/PR/nld`, an o32 MIPS I executable.

The 6.5 profile defaults to `ZRAM_KB=2560` for logical swap reservations
and `ZRAM_LIMIT_KB=512` for physical backing. IRIX reports 5120 blocks
of 512 bytes via `swap -l`. Storage grows on demand. A larger logical
device also increases the static slot index. See `build.trace` in the
SDK directory for the peak backing pages, occupied slots and allocation
failures in ares.

### Swap measurements on the 8 MiB target

After migrating the 21 IP64 utilities to shared 6.5 libc, the former
2048/384 KiB configuration reached the backing limit twice. During
`onetri`, IRIX denied a logical swap reservation to `nld` at `brk/sbrk`.
The current 2560/512 KiB configuration passed `make ares-sdk65`.
It compiled and ran `inspect`, then built and booted all three ROMs in
multiuser mode. The ROMs matched the IRIX 6.2 IDO output byte for byte.
Two additional ares runs used copies of the same 48 MiB cartridge EFS,
320×240 RGBA16 video, USB networking, a 1 MiB dynamic `/var` and the
IP64 runtime linker and `showprods`. Both built identical ROMs.

| SDK root | Lowest sampled free KiB | Peak `/var` backing KiB | Peak zram backing KiB | Peak slots |
| --- | ---: | ---: | ---: | ---: |
| Read-only | 156 | 196 | 128 | 71 |
| Read-write | 168 | 196 | 124 | 67 |

Both runs reported zero swap failures. Memory use varies between boots.
An earlier read-only SDK run reached 200 KiB free without swap writes.
The separate native IRIX build reached 40 KiB free with 80 KiB of zram
backing on the cartridge image. IRIX also checks logical swap reservations.

The following baseline used Foundation's o32 libc before the source
build replaced it. Each row is a separate multiuser ares boot with USB
networking, 320×240 RGBA16 video, a 48 MiB EFS and a 1 MiB dynamic `/var`.
To measure the current build, run
`make ares-sdk65 ZRAM_KB=2560 ZRAM_LIMIT_KB=512` and vary the two values.
The workload builds `inspect`, `bars`, `tiles`
and `onetri` in order. A failed row ends at the first linker error.

| Logical KiB | RAM cap KiB | Peak backing KiB | Peak occupied 4 KiB slots | Result |
| ---: | ---: | ---: | ---: | --- |
| 1024 | 384 | 368 | 192 | `nld` failed on `bars` |
| 1024 | 512 | 260 | 147 | `nld` failed on `bars` |
| 1536 | 384 | 364 | 191 | `nld` failed on `onetri` |
| 1536 | 512 | 368 | 192 | `nld` failed on `onetri` |
| 2048 | 384 | 372 | 194 | Three ROMs built and booted |
| 2048 | 512 | 360 | 189 | Three ROMs built and booted |

Both peaks are independent high-water marks. They can occur at different
times. All six runs reported `full=0`, `deferred=0` and `failures=0`.
IRIX denied logical swap reservations during `brk/sbrk` in the failed
runs. Raising only the physical cap did not resolve those failures.
The two successful builds produced byte-identical ROMs.
Repeating the Foundation test at 2048/384 KiB gave 368 KiB peak
backing and 193 peak slots. All three ROMs matched the earlier IRIX 6.2
IDO builds byte for byte. These measurements are from ares.

## Choose the guest compiler

The default is `COMPILER=ido71`. For the same compiler release as the
[Indy build host](../native/README.md), run the following on the Mac.

```sh
make dev-rootfs COMPILER=mipspro73
make ares-dev COMPILER=mipspro73
make sdk-rootfs COMPILER=mipspro73 SDK_ROOTFS_KB=49152
make ares-sdk COMPILER=mipspro73
```

| Guest compiler | IRIX development directory | With N64 SDK 2.0L |
| --- | --- | --- |
| IDO 7.1 | `out/dev/ido71` | `out/dev/sdk20l` |
| MIPSpro 7.30 | `out/dev/mipspro73` | `out/dev/sdk20l-mipspro73` |

Each directory has its own private `irix.efs` and emulator `test.efs`.
Both compilers use the same `out/irix-dev.z64` kernel. The choice affects
the guest tools only. The macOS kernel build and the native Indy targets
keep their existing compilers.

The MIPSpro profile installs the n32 launcher and the o32 C toolchain.
Use `cc -32` for C programs. The image omits the n32 code generator,
C++ compiler and Fortran compiler. In IRIX, `cc -32 -version` prints
`MIPSpro Compilers: Version 7.30` and returns a nonzero status. The ares
test checks this banner separately from the build exit status.

### MIPSpro system ID and optional FLEXlm utilities

The MIPSpro images include SGI's `/sbin/sysinfo` and links at
`/etc/sysinfo` and `/usr/bin/sysinfo`. Run `sysinfo -s` to check the
[IP64 system ID](../ip64/console.md#system-id). It prints `0`.

The unmodified MIPSpro 7.30 C compiler prints `Cannot find license file`
and continues compiling without an external FLEXlm installation. SGI
documents this behavior in the C front-end release notes, section 3.2.4.
The diagnostic remains visible in `build.log`. Installing the management
utilities provides no license and does not change this behavior.

The default is `MIPSPRO_LMUTIL=0`. To include the tools, add
`MIPSPRO_LMUTIL=1` to the build or test command on the Mac.

```sh
make dev-rootfs COMPILER=mipspro73 MIPSPRO_LMUTIL=1
make sdk-rootfs COMPILER=mipspro73 MIPSPRO_LMUTIL=1 SDK_ROOTFS_KB=49152
```

The installer supplies `/usr/sbin/lmutil` and eight relative links in
`/usr/sbin` named `lmcksum`, `lmdiag`, `lmdown`, `lmhostid`, `lmremove`,
`lmreread`, `lmstat` and `lmver`. Run `/usr/sbin/lmhostid -n` to print
the FLEXlm host ID. The executable and links use 298.5 KiB on EFS.
All images omit the license files, graphical manager and server daemons.
`ares-dev` and `ares-sdk` check `sysinfo -s` on MIPSpro and also check
`lmhostid` when the utilities are enabled.

## Choose the SDK root size

Set `SDK_ROOTFS_KB` in KiB on the Mac. For example, build a 48 MiB
image and check its free space with these commands.

```sh
make sdk-rootfs SDK_ROOTFS_KB=49152
out/macos-efs/efscat --space out/dev/sdk20l/irix.efs
```

The build prints the same report automatically. The setting also applies
to `sdk-test-rootfs`, `ares-sdk`, `ares-sdk-initstate`, `ares-sdk-multi`,
`ares-sdk-ftp` and `ares-sdk-commands`.
Repeat it on each invocation or export it in your shell. The 27 MiB non-SDK
profile, standard root, RAM disk and compressed swap are independent.

The 6.5 source profile requests 1024 inodes and uses the IP64 builds of
`hostname`, `logger` and `route`. These figures include IDO 7.1 and SDK 2.0L.
The standalone 16 MiB system has 7083.5 KiB and 198 inodes free.

| `SDK_ROOTFS_KB` | IRIX 6.5 image | Free KiB | Free inodes |
| ---: | --- | ---: | ---: |
| 40960 | 40 MiB minimum | 15566 | 472 |
| 49152 | 48 MiB default | 23710 | 728 |

The table below covers the 6.2 profiles. These measurements include the
[console commands](../ip64/console.md#console-commands)
and the IRIX 6.5.7m `netstat`. The 6.2 profiles use the shared o32
`hostname`, `logger` and `route` binaries from the IRIX 6.2 installer.
The default SDK image is intended for compilation under `/var`. Choose
48 MiB when saving projects on writable EFS. Free space varies with the
kernel build and EFS rounds the inode count to whole blocks per group.

Each entry below gives free space in KiB and the number of free inodes.

| SDK_ROOTFS_KB | Image size | IDO 7.1 | MIPSpro 7.30 | MIPSpro with lmutil |
| ---: | ---: | ---: | ---: | ---: |
| Without SDK | 27 MiB | 661.5 / 435 | 426 / 432 | 127.5 / 423 |
| 32768 | 32 MiB | 310 / 489 | 73.5 / 486 | Does not fit |
| 33024 | 32.25 MiB | — | — | 29.5 / 485 |
| 33792 | 33 MiB | — | — | 793 / 509 |
| 49152 | 48 MiB | 16694.5 / 233 | 16457 / 230 | 16158.5 / 221 |

The 6.2 default and minimum are 32768 KiB. With `MIPSPRO_LMUTIL=1`, the
default is 33792 KiB and the minimum is 33024 KiB. Use a decimal integer
in multiples of 4 KiB up to 130932 KiB.
The upper bound comes from the empty 128 MiB ares cartridge with its
firmware, ROMFS metadata and one fragmentation test sector. Check actual
free space with `usb-romfs list` in USB ROMFS mode. A physical cartridge
also needs room for the manager, kernel ROM, saves and your own files.
Replacing a 32 MiB root with a 48 MiB root takes 16 MiB of additional
ROMFS space. Keeping both requires a full 48 MiB free.

EFS allocates complete cylinder groups of 511 sectors. Very small size
increases can leave the usable space unchanged. Try increments of 256 KiB
or more. The table shows measurements for one kernel and package set.

**Each build creates a fresh filesystem.** Back up a writable root and
copy any work you want to keep before replacing it. The build leaves the
cartridge untouched. A larger EFS uses more flash without loading the
image into RAM.

## Boot the same EFS in either mode

Keep the kernel and EFS from the same build together. The 6.2 profiles
use `out/irix-dev.z64` and the 6.5 profiles use `out/irix-dev65.z64`.
For the 6.5 SDK, `make sdk-cart-kit65` stages both files under their
ROMFS names in `out/dev/sdk20l-irix65/n64cart/` and checks `SHA256SUMS`.
Install them in ROMFS as `irix-sdk.z64` and `irix-sdk.efs` and set
`root=romfs://irix-sdk.efs` for that ROM in the [SRAM environment](../ip64/bootenv.md).
Use SRAM 1 Mbit. The image includes the matching kernel ELF at `/unix`.
Allow about 34 MiB for the default SDK pair (35 MiB with `lmutil`) or 50 MiB for a 48 MiB EFS,
plus space for saves and the ROMs you plan to build.

The standard and development profiles share the same initial accounts.
Changes made with [`passwd`](../ip64/console.md#change-a-password) on a
writable cartridge apply only to that EFS. Keep the
host file `out/macos-efs/accounts/passwords` private. Boot with
`initstate=2` or omit the setting to start normal services and log in on
UART or TV. Keep the network private because Telnet and FTP send passwords in
clear text. For a maintenance shell with more free memory, set
`initstate=s` and enter the root password on UART.

The root volume defaults to read-only. The EFS file on flash is
uncompressed. `/tmp` points to `/var/tmp` on a separate sparse EFS in RAM.
The IDO and MIPSpro profiles both default to a 1 MiB limit
(`DEV_VAR_KB=1024`), with or without the N64 SDK. The development kernel
sets this limit when it formats `/var` at boot. Use `make dev-rom` to
rebuild the ROM alone or `make dev-rom DEV_VAR_KB=512` for the former
limit. The standard kernel defaults to 128 KiB without compression.

The [RAM disk](../README.md#writable-var) starts with two 4 KiB backing
pages and allocates more on demand. The kernel also stores a block map
and compression workspace. In ares the 1 MiB build left four fewer
4 KiB pages available at boot than the 512 KiB build. Compression is
on by default. Use
`make sdk-rootfs VAR_COMPRESS=0` to disable it. Files in RAM disappear
on reset.

The 1 MiB RAM disk has 338 usable inodes, including the ones occupied
by startup files. Run `df -i /var` before a build. To keep a project across
boots, use `rootrw=1` and [upload it by FTP](../ip64/console.md#ftp-file-transfers)
as `user`. Log in as the same account and run `cd` to reach
`/usr/people/user`. The root account starts in `/root`.

Both 6.2 development images include the IRIX `swap` utility. Their development
kernel enables [compressed swap](../README.md#compressed-swap) by default
with 1 MiB of logical space and a 384 KiB limit on dynamically allocated
page storage. Check `swap -l` for `/hw/disk/zram` and 2048 logical blocks.
Use `make dev-rootfs ZRAM_KB=0` or `make sdk-rootfs ZRAM_KB=0` to disable it.

The kernel can boot either image by its [ROMFS path](../ip64/romfs.md).
Use `/romfs` to save individual outputs across boots. Use `halt` before
switching off the console or `reboot` to reload the ROM. Both follow
the [IRIX shutdown path](../ip64/romfs.md#shutdown-and-reset), including
when the development image is mounted with `rootrw=1`.

## Build a native IRIX program on the N64

These commands work with either compiler and with or without the SDK.
Boot either image and log in as root. Run the following commands at
the IRIX prompt on UART or TV. The result is an o32 ELF executable
that runs under IRIX. For a standalone cartridge ROM, use the
[Nintendo 64 SDK guide](../sdk/README.md).

### Compile a C file with cc

Work in a new directory on the RAM disk. This works even with
`rootrw=0`. Enter the final `EOF` on a line of its own.

```sh
PATH=/usr/bin:/usr/sbin:/usr/bsd:/sbin:/usr/lib
TMPDIR=/var
export PATH TMPDIR
mkdir /var/irixdev
cd /var/irixdev
cat > greet.c <<'EOF'
#include <stdio.h>
int main(void)
{
    puts("Hello from IRIX on N64");
    return 0;
}
EOF
cc -32 -mips2 -old_ld -O1 -o greet greet.c
./greet
```

Expect `Hello from IRIX on N64`. Use `-32` for the o32 ABI and `-mips2`
for instructions supported by the VR4300. `-old_ld` selects the installed
o32 linker (`uld`) on the 6.2 profiles. The 6.5 profile already uses
`uld` by default. Use `-O0` to skip optimization during development.
The image carries a subset of the IRIX C headers and libraries.

### Use the installed IRIX makefile

From the same directory, build the supplied [CPU and ABI test](hello.c)
and SGI's [echo](../../orig/eoe/cmd/echo/echo.c). The makefile reads
sources from `/sdk` and writes executables in the current directory.

```sh
make -f /sdk/Makefile OPT=-O1 hello
./hello
rm hello
make -f /sdk/Makefile OPT=-O3 hello
./hello
make -f /sdk/Makefile echo
./echo IRIX ECHO OK
```

Look for `IRIX processor R4300`, `Hello from IRIX, int 4, pointer 4`
and `IRIX ECHO OK`. Use `./echo` to select the executable you just built.
For the full test, `/sbin/sh /sdk/irix` builds and runs `hello` at
`-O0`, `-O1` and `-O2`, then builds and runs `echo`. That script uses
`/var/hello` and `/var/echo`. Save any files with those names first.

### Keep the program across boots

`/var` and `/tmp` are volatile. If the boot log says
`EFS root mounted read-write` (`rootrw=1`), save both files under a
new name on the root volume. This example assumes a fresh root and
the working directory `/var/irixdev`.

```sh
mkdir /projects
cat greet.c > /projects/greet.c
cat greet > /projects/greet
chmod 755 /projects/greet
sync
/projects/greet
```

Run `/projects/greet` again after a clean reboot with `rootrw=1`. On
legacy IRIX 6.2 images, check the console links before
[switching a used SDK root back to read-only](../ip64/romfs.md#switch-a-used-sdk-root-back-to-read-only).
If the root is read-only,
save the source to a fresh ROMFS file with `cat greet.c > /romfs/greet.c`
and `sync`. On the next boot, copy it back into a RAM directory with
`cat /romfs/greet.c > greet.c` and repeat the `cc` command. ROMFS does
not store Unix execute permissions. Always use `halt` and wait for
`IP64 halted` before switching off the N64.

On a physical 8 MiB N64 running the 48 MiB SDK image in multiuser mode,
IDO 7.1 produced a 13,148-byte ELF identical to the ares build. After
`sync` and `reboot` through IPL3, `/var/irixdev` was gone. Both files in
`/projects` still matched the originals byte for byte, and the saved
executable printed `Hello from IRIX on N64` without recompilation.

## Test in ares

The ares tests use `test.efs` with separate credentials. They leave the
private `irix.efs` unchanged. The `ares-dev` and `ares-sdk` tests leave the UART
transcript in `build.log` and the emulator trace in `build.trace` beside
its EFS image. The frontend samples the
kernel's free page count and allocated RAM disk pages every 65,536
instructions from the first prompt. The minimum free count includes the
effects of kernel allocations and the file cache. This measures free
memory across the entire machine. A short-lived peak can fall between samples.
The maximum backing size counts the pages held by the RAM disk. Its block
map, codec and workspace are part of the kernel. The two extrema can occur
at different times.

### Compiler memory by stage

Run these targets on the Mac with both sets of compiler media available.
Each command builds two 27 MiB test images and boots them separately.
The default is multiuser. The two ares instances can run in parallel.

```sh
make -j2 ares-cc-rss
make -j2 ares-cc-rss ARES_INITSTATE=s
make -j2 ares-cc-rss CC_SAMPLE=expand DEV_VAR_KB=512
```

The [guest script](../tests/cc-rss) compiles one unmodified IRIX command
with `cc -32 -mips2 -old_ld -v -O2` under `/var`, then runs it on known
input. The host compares each source file in EFS against the original
before boot and checks the program output over UART. Look in
`out/dev/rss/<command>/<compiler>/` for `multi.log`, `multi.trace`,
`single.log` and `single.trace`. The trace includes one `CC` line per stage.

The tests inherit the development kernel's 1 MiB limit. With a 512 KiB
limit both compilers ran out of temporary space during `uopt` on
`deroff.c`. The normal optimizer threshold leaves `comline` unoptimized
in both builds. The last command uses 512 KiB to
reproduce the earlier `expand.c` measurements. Both profiles keep the
same 8 MiB RDRAM, 320×240 RGBA16 display and USB configuration.

The [ares observer](../ares/rss.hpp) reads the current process at each
return to user mode, including returns from page faults. It uses the
matching o32 kernel layout and the same resident region counts as
`/proc` in IRIX, checked against the software-valid page table entries.
The test enables deterministic entropy in ares to repeat the sequence
of random TLB replacements. No profiler runs inside the guest.

* `RSS` is the largest observed resident size of the named process.
  `driverwrap` and `driver` occupy the same PID across `exec`.
  Forked copies of the driver are excluded until the new program runs.
* `with_driver` is the largest simultaneous set of physical frames
  mapped by the stage and its waiting driver. A shared library page
  counts once. The two peaks can occur at different times.
* Both values exclude kernel allocations, unmapped file cache, swap
  backing and RAM disk storage. A transient peak inside a syscall can
  fall between observations. Use the separate system-wide counters
  for free memory, RAM disk backing and compressed swap.

The table shows peaks in KiB for the 673-line `deroff.c`. Each pair
gives **stage RSS / unique frames in the stage and driver** at their
respective peaks. The first two rows run without a child. In this
configuration `cfe` handles preprocessing and `old_ld` points to `uld`.

| Stage | Multiuser IDO 7.1 | Multiuser MIPSpro 7.30 | Single-user IDO 7.1 | Single-user MIPSpro 7.30 |
| --- | ---: | ---: | ---: | ---: |
| `driverwrap` | 440 | 424 | 440 | 424 |
| `driver` | 736 | 820 | 760 | 836 |
| `cfe` | 1964 / 2256 | 1924 / 2320 | 1960 / 2252 | 1920 / 2316 |
| `uopt` | 2212 / 2588 | 2192 / 2680 | 2212 / 2588 | 2192 / 2676 |
| `ugen` | 2564 / 2924 | 2528 / 3004 | 2564 / 2924 | 2528 / 3000 |
| `as1` | 2644 / **3008** | 2668 / **3096** | 2752 / **3112** | 2732 / **3200** |
| `uld` | 1820 / 2156 | 1796 / 2228 | 1820 / 2184 | 1796 / 2260 |

The assembler and driver together peaked 88 KiB lower with IDO in both
modes. In single-user mode both systems kept at least 748 KiB free at
the sampling points and neither used swap. In multiuser mode the minima
were 92 KiB for IDO and 132 KiB for MIPSpro. Compressed swap used up to
96 and 92 KiB respectively. Both RAM disks used up to 472 KiB of backing
in multiuser mode. Reclaim and swapping can lower a process's resident
count under pressure, so the smaller multiuser peaks do not imply more
headroom. Both tools produced a working 73,384-byte o32 executable.
On a second cold boot of each multiuser `deroff` image, the UART log
and ares trace matched the corresponding first run byte for byte.

The smaller 175-line `expand.c` peaked in `ugen`. The generator alone
used 2,008 KiB with IDO and 1,972 KiB with MIPSpro. Including the waiting
driver brought the peaks to 2,368 and 2,448 KiB respectively. Neither
multiuser build used swap. The two workloads favor IDO by 80–88 KiB
for the compiler processes together. For larger builds the extra free
memory from booting single-user is more significant.

### MIPSpro 7.30 on 8 MiB

The following runs used the same IP64 kernel, 320×240 RGBA16 video, USB,
a compressed 512 KiB `/var` and 1 MiB of logical swap capped at 384 KiB
of RAM. These measurements predate the additional console utilities. The native tests used a 25 MiB EFS and the SDK tests used 30 MiB.
To repeat a test in single-user mode, add `ARES_INITSTATE=s` to
`make ares-dev COMPILER=mipspro73` or `make ares-sdk COMPILER=mipspro73`.

| Compiler | Test | Mode | Min free KiB | Peak /var KiB | Peak swap RAM KiB | Swap writes / reads |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| IDO 7.1 | IRIX | Multiuser | 96 | 16 | 80 | 102 / 28 |
| MIPSpro 7.30 | IRIX | Multiuser | 0 | 16 | 60 | 71 / 32 |
| MIPSpro 7.30 | IRIX | Single-user | 700 | 12 | 0 | 0 / 0 |
| IDO 7.1 | SDK | Multiuser | 100 | 200 | 108 | 54 / 14 |
| MIPSpro 7.30 | SDK | Multiuser | 132 | 200 | 100 | 51 / 16 |
| MIPSpro 7.30 | SDK | Single-user | 660 | 196 | 0 | 0 / 0 |

All native runs built and executed `hello` at `-O0`, `-O1` and `-O2` and
compiled and ran the IRIX `echo` source. The multiuser MIPSpro run sampled
zero free pages and recorded two deferred swap reservations. It completed
with no swap I/O errors. Keep compressed swap enabled for multiuser builds.
For larger sources, single-user mode left more headroom in both tests.

The three SDK ROMs matched byte for byte across these runs. Each passed
the [ares boot checks](#nintendo-64-sdk-20l). A separate 48 MiB MIPSpro
SDK image passed the default, `initstate=s` and `initstate=2` boot tests.
The memory samples in the table come from ares.

With the [console tools](../ip64/console.md#console-commands) installed,
the 48 MiB MIPSpro image built all three SDK ROMs in multiuser mode in
ares. The sampled minimum free memory was 120 KiB. The RAM disk used up
to 200 KiB of backing and compressed swap used up to 128 KiB. All three
ROMs matched the 32 MiB IDO build byte for byte and passed the boot tests.

### MIPSpro 7.30 on a physical N64

An 8 MiB N64 booted the 48 MiB SDK image in multiuser mode with USB
connected and the root mounted read-write. All builds ran in a fresh
directory under `/var`. The stock compiler reported version 7.30 and
printed the missing license file warning. It built and ran `hello` at
`-O0`, `-O1` and `-O2` and the original IRIX `echo` at `-O1`.

The console built `bars.z64` (4,864 bytes), `tiles.z64` (4,768 bytes) and
`onetri.z64` (45,296 bytes) with SDK 2.0L. All three UART transfers matched
the MIPSpro and IDO builds from ares byte for byte. The transferred files
passed the [ares boot checks](#nintendo-64-sdk-20l).

The 1 MiB compressed swap device had 2,048 free 512-byte blocks before
compilation, 1,984 after the IRIX tests and 1,920 after the SDK builds.
The last reading represents 64 KiB of logical swap in use. These snapshots
do not measure peak usage or physical RAM consumed by compressed pages.

## Nintendo 64 SDK 2.0L

The SDK profile needs the 4 KiB libdragon boot image at
`$(HOME)/Work/N64/libdragon/boot/bin/ipl3_compat.z64`. Set `IPL3_COMPAT` to
override this path. The [guest makefile](../sdk/Makefile) uses SGI C,
`old_ld -r`, `libultra_rom.a`, the SDK's `makerom` and `nld`. The guest
copies bytes 64 through 4095 of the libdragon image into each result with
`dd` so ares can start it through the retail PIF. The SDK header and program
payload are preserved.

The linker `nld` reserves more address space than it uses. The default
swap device covered the extra reservation in ares. On a physical N64,
[`onetri` can exhaust logical swap under `make`](../../TODO.md#reproduce-the-nld-failure).
When booted without that device,
the [SDK test script](../sdk/build) falls back to `swap -a -v 2048` on an
empty file. This allows 1 MiB of virtual reservations until reset.
The empty file cannot store pages.

`makerom` checks the installed development tools with
`/usr/sbin/showprods -D 1 dev`. The 6.2 profiles use SGI's original
`showprods`, `libinst.so` and `libC.so.1`. The 6.5 SDK profile uses
[IP64 showprods](irix65/showprods.c), linked only against the rebuilt
`libc.so.1`. It shares the [v5, v8 and v9 descriptor parser](product.h) with the host and
supports product names, listing installed products, `-n` and `-D 1|2|3`.
It displays all installed branches of each product, including additions
made with [IP64 inst](USB.md#installing-sgi-packages).
The [host writer](product.c) uses the SGI v8 product descriptor to
register `dev.sw.lib`. The 6.2 profiles install `crt1.o` and `crtn.o` from
this subsystem. The 6.5 profile builds both from source and uses the
product record for `makerom`. The writer preserves the media version and
uses the EFS build time as the installation date. The cartridge profile
registers only that development system branch. The USB profile also
records `ultra.dev` and the compiler documentation. Neither tracks file ownership.

At boot, [init](../sdk/inittab) links `/var/inst` to `/usr/lib/inst` on
the root volume in both modes. Run `showprods -n dev` to see the numeric
version. The ares test checks the same query as `makerom`. The expected
`dev` product is Development System 7.1 with IDO and Development System
6.2 with MIPSpro. This version identifies the distribution recorded in the product database.
Use the MIPSpro compiler banner to identify the compiler itself.

SDK 2.0L's `makerom` also compares the complete output of `/sbin/uname -r`
against `5.3`, `6.2`, `6.3` and `6.4`. Both `6.5` and `6.5-IP64_O32`
trigger its "Trying 6.x" message. The tool then follows the same code
path as for the recognized 6.x releases.

For interactive builds, follow the [SDK shell instructions](../sdk/README.md#start-a-build-session-on-the-n64).
If you disabled compressed swap, run this once as root before linking.

```sh
if test ! -b /hw/disk/zram && test ! -f /var/vswap; then
    : > /var/vswap
    swap -a -v 2048 /var/vswap
fi
```

The automated `make ares-sdk` test sends the binaries over the emulated
UART with output processing disabled. The host boots each captured image
in a fresh ares process.

* `bars.z64` and `tiles.z64` exercise libultra VI modes. The test checks all
  76,800 pixels per image and saves PNG previews.
* `onetri.z64` uses the SDK demo sources, spec and F3DEX2 microcode.
  The headless test checks RSP/RDP progress and four alternating VI buffer
  addresses. It does not verify triangle pixels without a rasterizer.

Successful runs publish these files beside the selected SDK `test.efs`.

### Hardware results with the 6.5 source build

A physical 8 MiB N64 booted the 48 MiB SDK image with `rootrw=1`, USB
Ethernet, a 320×240 RGBA16 console and both logins enabled. IDO 7.1 built
and ran `hello` at `-O0` through `-O3`, SGI's `echo` at `-O1` and the
IP64 `inspect` example at `-O0`. The latter read PID 1 and reported
`proc=284 ifnet=168 kna=4824`. All builds ran under `/var`.

The three ROMs built on that console matched the corresponding ares
output byte for byte over UART. After `sync`, `cmp` also verified each
copy in `/romfs` against its build output.

| File | Bytes | POSIX `cksum` |
| --- | ---: | ---: |
| `bars.z64` | 4864 | 2363940490 |
| `tiles.z64` | 4768 | 1200496326 |
| `onetri.z64` | 45296 | 3143357654 |

The ROM boot and display checks for this build ran in ares.

### Native builds with a USB root

The same 8 MiB N64 also booted the [512 MiB USB EFS copy](../ip64/usb-storage.md#physical-n64-test)
read-only in multiuser mode. With only zram enabled for swap, IDO 7.1
built and ran `hello` and produced all three SDK 2.0L ROMs. The stock
`/sbin/sh` left `$PWD` unset, so use an explicit directory for `TMPDIR`.
Run the following in a fresh directory on the RAM disk.

```sh
mkdir -m 700 /var/usbchk && cd /var/usbchk || exit 1
TMPDIR=/var/usbchk
PATH=/usr/bin:/usr/sbin:/sbin:/usr/lib
ROOT=
TOOLROOT=
export TMPDIR PATH ROOT TOOLROOT
make -f /sdk/Makefile OPT=-O0 hello && ./hello
make -f /sdk/N64.mk all && cksum *.z64
```

The sizes and checksums matched the table above, both on the console
and after binary FTP transfer through the RTL8150 on the same hub.
The transferred ROMs passed the ares pixel checks for `bars` and `tiles`
and the RSP, RDP and VI buffer checks for `onetri`. Files in `/var` are
lost at shutdown.

### Earlier hardware results

On a physical 8 MiB N64 with the 29 MiB SDK image, the kernel mounted EFS
read-write with `rootrw=1`. After a 4.5 MiB memory test filled the 1 MiB
compressed swap device, all three examples built in the same multiuser
session. The UART transfers matched the ares builds byte for byte.
The final `swap -l` reported 1656 of 2048 blocks free. These counters
measure logical swap slots. They do not measure compressed RAM use.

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
320×240 RGBA16 output and a 512 KiB RAM disk. Use
`make ares-sdk DEV_VAR_KB=512` with `VAR_COMPRESS=0` or `VAR_COMPRESS=1`.
Add `ARES_INITSTATE=s` for the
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

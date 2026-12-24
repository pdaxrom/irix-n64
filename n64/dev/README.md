# Native C development on IP64

This profile boots the IP64 IRIX 6.5.7m kernel with an IRIX 6.2 userland and
SGI IDO 7.1 or MIPSpro 7.30. The Mac builds the kernel and packages the
filesystem. Run the compiler inside IRIX on a physical 8 MiB N64 or in ares.
For shell commands and a sample project, see [Using the N64 SDK on IRIX](../sdk/README.md).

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
| `IRIX/irix62/devopts-7.1/dist` | IDO only. IDBs and selected images from `c_dev`, `compiler_dev`, `dev`, `compiler_eoe` and `c_eoe`. SDK builds also read the `dev` product descriptor. |
| `IRIX/irix62/devf` | MIPSpro only. IDBs and software images for `c_dev`, `compiler_dev` and `compiler_eoe`, plus `compiler_dev.hdr` and `compiler_eoe.sw32`. Optional FLEXlm utilities require `license_eoe.idb` and `license_eoe.sw`. |
| `IRIX/irix62/devlibs` | MIPSpro only. `dev.idb` and `dev.sw` supply the IRIX startup objects. SDK builds also read `dev`. |
| `IRIX/irix65x/mipspro-7.3/dist` | MIPSpro only. Use `c_fe.idb` and `c_fe.sw` from the IRIX 6.2 distribution. Set `MIPSPRO73` to override this directory. Avoid `dist6.5`. |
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
| `make dev-rootfs` | Development ROM and `out/dev/ido71/irix.efs`, 27 MiB |
| `make ares-dev` | Build both images and run the native IRIX tests |
| `make sdk-rootfs` | Development ROM and `out/dev/sdk20l/irix.efs` including SDK 2.0L, 32 MiB by default |
| `make ares-sdk` | Build the development kernel and SDK image, compile and test three ROMs |
| `make ares-sdk ARES_INITSTATE=s` | Compile and boot the same three ROMs from single-user mode |
| `make ares-sdk-initstate` | Check default, single-user and level 2 startup using one SDK filesystem |
| `make ares-sdk-multi` | Check concurrent logins and services with the SDK installed |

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

These measurements include the [console commands](../ip64/console.md#console-commands)
and the IRIX 6.5.7m `netstat`. Development images use the shared o32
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

The default and minimum are 32768 KiB. With `MIPSPRO_LMUTIL=1`, the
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

Keep `out/irix-dev.z64` with the EFS built by the same command. For
example, install them in ROMFS as `irix-sdk.z64` and `irix-sdk.efs` and set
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
o32 linker (`uld`). The n32 linker exhausted logical swap during the
initial tests. Use `-O0` to skip optimization during development.
The image carries a subset of the IRIX C headers and libraries.

### Use the installed IRIX makefile

From the same directory, build the supplied [CPU and ABI test](hello.c)
and SGI's [echo](../../orig/eoe/cmd/echo/echo.c). The makefile reads
sources from `/sdk` and writes executables in the current directory.

```sh
make -f /sdk/Makefile OPT=-O1 hello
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

Run `/projects/greet` again after a clean reboot with `rootrw=1`. Before
[switching a used SDK root back to read-only](../ip64/romfs.md#switch-a-used-sdk-root-back-to-read-only),
check the console links. If the root is read-only,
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
`/usr/sbin/showprods -D 1 dev`. The SDK image includes the IRIX 6.2
`showprods`, `libinst.so` and `libC.so.1`. The [host reader](product.c)
uses the SGI v8 product descriptor to register `dev.sw.lib`, which supplies
`crt1.o` and `crtn.o`. It preserves the media version and uses the EFS build
time as the installation date. This minimal catalog covers just that branch
of the development system. It does not track individual files or other products.

At boot, [init](../sdk/inittab) links `/var/inst` to `/usr/lib/inst` on
the root volume in both modes. Run `showprods -n dev` to see the numeric
version. The ares test checks the same query as `makerom`. The expected
`dev` product is Development System 7.1 with IDO and Development System
6.2 with MIPSpro. This version identifies the startup object package.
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

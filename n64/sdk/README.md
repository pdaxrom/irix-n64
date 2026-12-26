# Using the N64 SDK on IRIX

Build a Nintendo 64 ROM on the console itself. The SDK image includes
SGI IDO 7.1 or MIPSpro 7.30, the Nintendo 64 SDK 2.0L tools, libultra and three examples.
The compiler and linker run on the VR4300. Use an Expansion Pak for
8 MiB of RAM.

For a command you can run at the IRIX shell prompt, follow
[Build a native IRIX program on the N64](../dev/README.md#build-a-native-irix-program-on-the-n64).
The same SDK image supports both workflows.

For the full source-built system with the SDK demonstration tree, Kit 5.2,
manuals and the o32 NIFF commands, see the [512 MiB USB profile](../dev/USB.md).

## Prepare the cartridge on the Mac

Skip this step if the console already boots the SDK image. Follow the
[installer prerequisites](../dev/README.md#inputs), then run this at the
repository root for a 48 MiB EFS.

```sh
make sdk-rootfs SDK_ROOTFS_KB=49152
rom=out/irix-dev.z64
image=out/dev/sdk20l/irix.efs
```

For [MIPSpro 7.30](../dev/README.md#choose-the-guest-compiler), use this pair of commands instead.

```sh
make sdk-rootfs COMPILER=mipspro73 SDK_ROOTFS_KB=49152
rom=out/irix-dev.z64
image=out/dev/sdk20l-mipspro73/irix.efs
```

For the [IRIX 6.5 source build with IDO 7.1](../dev/README.md#irix-65-source-build),
use its matching development kernel and 48 MiB image. The guest uses
[o32 tools](../dev/README.md#o32-compiler-and-object-tools) throughout.
`ld` and `old_ld` both invoke `uld`. The SDK keeps its own `nld` linker.
The standalone `make rootfs65` image boots the same kernel and
[IP64 runtime linker](../dev/README.md#ip64-runtime-linker) without the
guest development tools. The following command builds the SDK image,
checks the installed files and stages the matching pair locally. It
leaves the cartridge untouched.

```sh
make sdk-cart-kit65
kit=out/dev/sdk20l-irix65/n64cart
(cd "$kit" && shasum -a 256 -c SHA256SUMS)
rom=$kit/irix-sdk.z64
image=$kit/irix-sdk.efs
```

Choose a [smaller image](../dev/README.md#choose-the-sdk-root-size) if
needed. With the N64 off and N64cart in USB ROMFS mode, install the
following pair. Back up any existing files with those names, especially
if you have been writing to the root volume.

| File on the Mac | Name in the ROMFS root |
| --- | --- |
| `$rom` from the selected build | `irix-sdk.z64` |
| `$image` from the selected build | `irix-sdk.efs` |

For a first installation, check the directory and available space.

```sh
cart="${N64CART:-$HOME/Work/N64/N64cart}/utils/usb-romfs"
"$cart" list
```

If both names are unused and the pair fits, upload and verify it from
the same Mac shell. Leave the N64 off until both comparisons succeed.

```sh
(
    set -e
    umask 077
    check=$(mktemp -d out/sdk-check.XXXXXX)
    "$cart" push "$image" irix-sdk.efs
    "$cart" pull irix-sdk.efs "$check/irix-sdk.efs"
    cmp "$image" "$check/irix-sdk.efs"
    "$cart" push "$rom" irix-sdk.z64
    "$cart" pull irix-sdk.z64 "$check/irix-sdk.z64"
    cmp "$rom" "$check/irix-sdk.z64"
)
```

Use the private `irix.efs` for hardware. The emulator uses a separate
`test.efs`. Select SRAM 1 Mbit for `irix-sdk.z64` and set these
[boot variables](../ip64/bootenv.md) in N64cart Manager.

```text
root=romfs://irix-sdk.efs
rootrw=0
initstate=2
```

The examples work with a read-only root. Use `rootrw=1` to keep files
inside EFS, for example in `/projects`. Check the [console links before
switching back to read-only](../ip64/romfs.md#switch-a-used-sdk-root-back-to-read-only).
Changes inside the image will be lost if you replace it with a fresh
build. Leave `initstate` unset for
the same multiuser default, or set `initstate=s` for a maintenance shell
on UART with more memory available.

## Start a build session on the N64

Launch `irix-sdk.z64`. Log in as `root` on the TV keyboard or UART
(115200, 8N1, no flow control). The Mac stores the generated password in
`out/macos-efs/accounts/passwords`. Keep this file private.

Check space for sources, temporary files and new ROMs before building.

```sh
df -k / /var /romfs
du -sk /sdk
```

Use `du -sk /projects` if you keep sources there on a writable EFS.
To watch the compiler from a second UART or Telnet session, run
[`top -I -s 2`](../ip64/console.md#system-monitoring).

Run the following commands in the IRIX shell. Use a new directory so
that the example makefile can clean its intermediate files safely.

```sh
PATH=/usr/bin:/usr/sbin:/usr/bsd:/sbin:/usr/lib
ROOT=
TOOLROOT=
TMPDIR=/var
export PATH ROOT TOOLROOT TMPDIR
mkdir /var/n64
cd /var/n64
showprods -D 1 dev
showprods -n dev
swap -l
```

Expect `Development System, 7.1` with IDO or `Development System, 6.2`
with MIPSpro. Both use `/hw/disk/zram`. The regular development
kernel supplies 2048 logical swap blocks of 512 bytes each. The IRIX
6.5 source profile supplies 5120 blocks. On a kernel
built with `ZRAM_KB=0`, see the [linker reservation notes](../dev/README.md#nintendo-64-sdk-20l).
For both IDO and MIPSpro the compressed `/var` RAM disk defaults to a
1 MiB limit (`DEV_VAR_KB=1024`). It starts with 8 KiB of backing storage
and grows on demand. Both `/var` and `/tmp` lose their contents on reset.
A larger root image leaves this limit unchanged.

## Build a demo and save the ROM

Build one target at a time. Start with the NTSC color bars.

```sh
make -f /sdk/N64.mk bars.z64
ls -l bars.z64
```

The [makefile](Makefile) runs `cc`, `old_ld`, `makerom` and `dd`.
On IP64, `makerom` prints `Operating system not recognized.  Trying 6.x ...`.
That warning is expected. Wait for the final `dd` and a successful return
to the prompt. A build can take several minutes on the console.

Save the result as a new file in [ROMFS](../ip64/romfs.md). Check
the destination first and choose another name if it exists. This step
requires free space **outside** the EFS image and works with `rootrw=0`.

```sh
ls -l /romfs
test ! -f /romfs/bars.z64 && cat bars.z64 > /romfs/bars.z64
wc -c bars.z64 /romfs/bars.z64
sync
```

Check that both sizes agree before cleaning. Keep the source or a host
backup for anything you cannot rebuild. To try another demo, repeat the
save step with its own filename before the next `clean`.

```sh
make -f /sdk/N64.mk clean
make -f /sdk/N64.mk tiles.z64
```

| Target | Source on the console | Expected output |
| --- | --- | --- |
| `bars.z64` | `/sdk/video.c` with `-DBARS` | Eight vertical color bars |
| `tiles.z64` | `/sdk/video.c` | Two-color checkerboard |
| `onetri.z64` | `/usr/src/PR/demos/onetri/` | SDK triangle demo using F3DEX2 |

To build the SDK example, run `make -f /sdk/N64.mk clean` after saving
your last ROM, then `make -f /sdk/N64.mk onetri.z64`. Avoid parallel
builds. The targets share `codesegment.o` and compiler scratch space.

To **run** a saved ROM, type `halt` and wait for `IP64 halted`. Power
cycle the N64 and choose the saved `.z64` in the manager. The IRIX
`reboot` command reloads the current kernel. Never press RESET during
a write. See [shutdown and RESET](../ip64/romfs.md#shutdown-and-reset).

## Build your own single-file ROM

Start in a new directory with the environment above. This example uses
the shipped checkerboard as a template. Replace `main.c` with your own
source when ready. To bring in source from the cartridge, use
`cat /romfs/main.c > main.c`.

```sh
mkdir /var/myrom
cd /var/myrom
cat /sdk/video.c > main.c
cc -32 -non_shared -G 0 -mips2 -O0 -c -o main.o main.c
/usr/lib/old_ld -r -o codesegment.o main.o /usr/lib/libultra_rom.a
makerom -r myrom.z64 /sdk/spec
dd if=/sdk/ipl3_compat.z64 of=myrom.z64 bs=64 skip=1 seek=1 conv=notrunc
ls -l myrom.z64
```

The [spec file](spec) expects `codesegment.o`, a `void boot(void)` entry
point and a stack at `0x803ff000`. The last command that writes the ROM
installs the libdragon IPL3 boot code at bytes 64–4095 while preserving
the SDK header and game data. For a program with separate code and data
segments, use the `onetri` make rules and its own spec as a starting point.
Save both your source and the ROM before powering off.

## Common problems

* **No space left** — check `df -k /var` and `df -i /var`. The compiler
  needs both data blocks and free inodes in `/tmp` (`/var/tmp`). Clean
  old build directories or increase `DEV_VAR_KB` when building the ROM.
  `SDK_ROOTFS_KB` controls space inside the root EFS. ROMFS free space
  limits the size of standalone ROMs on the cartridge.
* **Read-only file system** — build under `/var`. To write inside EFS,
  check for `EFS root mounted read-write` on UART after boot.
* **Linker out of memory** — check `swap -l`, close unused sessions
  or boot with `initstate=s`. Keep the framebuffer at 320×240 RGBA16.
  If `nld` fails during `onetri` after `codesegment.o` was built, keep
  the objects and [run the final steps directly](../../TODO.md#workaround-and-verification).
* **Binary output on UART** — `/sdk/build` is the automated ares transfer
  script. For interactive work use `make -f /sdk/N64.mk` with a target.

On the Mac, `make ares-sdk SDK_ROOTFS_KB=49152` builds the examples in
emulated IRIX and boots the captured ROMs. Use `make ares-sdk65` for
the 6.5 profile. Run `make ares-dev65` for native IRIX builds and
`make ares-libm65` to test its
[source-built math library](../dev/README.md#o32-math-library) separately.
See the [test results and
memory limits](../dev/README.md#sdk-build-memory-on-8-mib).

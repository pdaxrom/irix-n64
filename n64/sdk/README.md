# Build an N64 ROM inside IRIX

## Prepare the cartridge

On the Mac, supply the [6.5 SDK inputs](../dev/README.md#inputs). Run from
the repository root.

```sh
make -j6 sdk-cart-kit65
kit=out/dev/sdk20l-irix65/n64cart
name=irix-sdk
```

Follow [Install on N64cart](../README.md#install-on-n64cart) with these
variables. In ROM Manager select **SRAM 1 Mbit** for `irix-sdk.z64` and set
the [boot environment](../ip64/bootenv.md).

```text
root=romfs://irix-sdk.efs
rootrw=0
initstate=2
```

## Build a demo

Launch `irix-sdk.z64` and log in as root. Use a fresh directory.
The [guest makefile](Makefile) shares `codesegment.o` between targets,
so build one at a time.

```sh
PATH=/usr/bin:/usr/sbin:/usr/bsd:/sbin:/usr/lib
ROOT=
TOOLROOT=
TMPDIR=/var
export PATH ROOT TOOLROOT TMPDIR
mkdir /var/n64
cd /var/n64
df -k /var /romfs
make -f /sdk/N64.mk bars.z64
```

`makerom` can print `Operating system not recognized.  Trying 6.x ...`.
Wait for the final `dd` to install IPL3. Save the result to an unused name
in [ROMFS](../ip64/romfs.md) before cleaning or powering off.

```sh
test ! -f /romfs/bars.z64 && cat bars.z64 > /romfs/bars.z64
cmp bars.z64 /romfs/bars.z64 && sync
```

Run `halt`, wait for `IP64 halted`, power cycle and select `bars.z64`
in ROM Manager. Expect eight vertical color bars. For a checkerboard
or the SDK triangle, run `make -f /sdk/N64.mk clean` in the demo directory
and rebuild with `tiles.z64` or `onetri.z64`.

## Build your own ROM

In another empty directory, use [video.c](video.c) as a starting point.
The [spec](spec) expects `codesegment.o` and a `void boot(void)` entry point.

```sh
cat /sdk/video.c > main.c
cc -32 -non_shared -G 0 -mips2 -O0 -c -o main.o main.c
/usr/lib/old_ld -r -o codesegment.o main.o /usr/lib/libultra_rom.a
makerom -r myrom.z64 /sdk/spec
dd if=/sdk/ipl3_compat.z64 of=myrom.z64 bs=64 skip=1 seek=1 conv=notrunc
```

## If the linker runs out of memory

Check `swap -l` and [temporary space](../dev/README.md#space-and-memory).
Close unused sessions or boot with `initstate=s` and the default 320×240
16-bit display. On an 8 MiB N64, `nld` can fail during `onetri` under
MIPSpro even with free disk space. If `codesegment.o` and the demo objects
are complete, keep them and run the last steps directly after Make exits.

```sh
T=/usr/src/PR/demos/onetri
makerom -I"$T" -r onetri.z64 "$T/spec" &&
    dd if=/sdk/ipl3_compat.z64 of=onetri.z64 bs=64 skip=1 seek=1 conv=notrunc &&
    cksum onetri.z64
```

On the Mac, `make ares-sdk65` builds and boots the examples in
[ares](../ares/README.md). For the 6.2 image use `make ares-sdk`.

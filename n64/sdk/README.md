# Build and run an N64 ROM on the console

The IRIX 6.5 SDK kit includes IDO 7.1 and Nintendo 64 SDK 2.0L. With an
Expansion Pak (8 MiB) and N64cart, you can compile the SDK's `onetri` demo
on the N64 and save it directly to the cartridge. If the kit is already
installed, [start in IRIX](#build-onetri-in-irix).

## Prepare the cartridge

On Linux or macOS, supply the [6.5 SDK inputs](../dev/README.md#inputs).
Run from the repository root to package the SDK and
[check the installed headers](../dev/README.md#check-an-image).

```sh
make -j6 sdk-cart-kit65 check-sdk-rootfs65
kit=out/dev/sdk20l-irix65/n64cart
name=irix-sdk
```

Follow [Install on N64cart](../README.md#install-on-n64cart) with these
variables. Allow 50 MiB for the pair and leave space for the demo.

### Set the boot variables

If using USB peripherals, disconnect the cartridge USB port from the
computer while the N64 is off. Use a [powered hub with isolated VBUS](../ip64/usb.md#connect-peripherals).
UART is separate.

In ROM Manager highlight `irix-sdk.z64` and press **Start → ROM Options**.
Set **Save Type** to **SRAM 1M** and **IP64 Boot Env** to **Override (.env)**.
In the editor, save the following variables to `/saves/irix-sdk.env`.
Add `usbmode=host` if using USB peripherals.

```text
root=romfs://irix-sdk.efs
rootrw=0
kernname=/unix
initstate=2
```

## Build onetri in IRIX

Launch `irix-sdk.z64` for the cartridge kit. If you already booted the
[full SDK from USB](../dev/USB.md#boot-the-installed-image), stay in
that session. Log in as `root` on [UART or TV](../ip64/console.md#login).

Run the following commands **on the N64**. The [makefile](Makefile) reads
the sources from `/usr/src/PR/demos/onetri`. Build in RAM under `/var` so
the SDK can stay read-only.

```sh
PATH=/usr/bin:/usr/sbin:/usr/bsd:/sbin:/usr/lib
ROOT=
TOOLROOT=
TMPDIR=/var
export PATH ROOT TOOLROOT TMPDIR
df -k /var /romfs
mkdir /var/tri$$ && cd /var/tri$$ && make -f /sdk/N64.mk onetri.z64
```

The build takes several minutes. `makerom` may print
`Operating system not recognized.  Trying 6.x ...` and continue.
Wait for the final `dd` to install IPL3 (`63+0 records out`) and the shell
prompt to return. If linking fails, see [memory limits](#if-the-linker-runs-out-of-memory).

## Save and run onetri

In the same shell, copy the ROM to [cartridge flash](../ip64/romfs.md)
and compare it byte for byte. If the name is taken, choose another
`.z64` name for `dst`. Files in `/var` disappear at power-off.

```sh
dst=/romfs/onetri.z64
test -s onetri.z64 && test ! -f "$dst" &&
    cat onetri.z64 > "$dst" &&
    sync && cmp onetri.z64 "$dst" && cksum "$dst" && echo VERIFIED
```

1. Run `halt` only after you see `VERIFIED`. If it is missing, check the
   build output, destination name and free space while the ROM is still in RAM.
2. Wait for **`IP64 halted`**, then switch the N64 off and back on.
   `reboot` reloads IRIX.
3. In ROM Manager select `onetri.z64` in the cartridge root and press **A**.
   On the TV, a **multicolored square rotates on a blue background**.
   The demo has no UART output.

For color bars or a checkerboard, substitute `bars.z64` or `tiles.z64`
in the build and copy commands. Use a fresh directory for each demo or
run `make -f /sdk/N64.mk clean` between builds. They share `codesegment.o`.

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
[ares](../ares/README.md).

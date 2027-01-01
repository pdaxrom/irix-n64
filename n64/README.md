# Nintendo 64 (IP64)

Use an Expansion Pak for **8 MiB of RDRAM**, an initialized N64cart
and a separate UART connection. The standard 16 MiB image contains
the source-built IRIX 6.5.7m system with disk tools and audio. To
[build and run `onetri` on the N64](sdk/README.md), choose the
[SDK kit](dev/README.md#irix-65).

[Choose an image](../docs/images.md#ip64) · [Install](#install-on-n64cart) ·
[First boot](#first-boot) · [Hardware and storage](#storage-and-devices) ·
[Development and tests](#code-and-tests)

## Build

Prepare the [host tools](../docs/building.md) and [EFS inputs](efs/README.md#inputs).
Run from the repository root to package the standard kit and
[check its filesystem](dev/README.md#check-an-image) in one build.

```sh
make -j6 cart-kit check-rootfs65
kit=out/macos-efs/n64cart
name=irix
```

The kit pairs `out/irix-dev65.z64` with the matching `/unix` inside EFS.
After kernel changes, rebuild the kit and install both files together.
For the smaller [test images](../docs/images.md#test-images), use
[`make board` or `make rom`](ido/README.md#ip64-build-targets).

## Install on N64cart

Use this procedure for the standard kit or the SDK cartridge kit.
For separate files, use [standalone images](#standalone-images).
For a 1 GiB USB root, [upload only the ROM](dev/USB.md#upload-the-rom).

Switch the N64 off and put the cartridge in USB ROMFS mode. Use the
same shell where you set `kit` and `name` above.
For the [6.5 SDK kit](sdk/README.md) use its directory and name instead.

```sh
cart="${N64CART:-$HOME/Work/N64/N64cart}/utils/usb-romfs"
(cd "$kit" && shasum -a 256 -c SHA256SUMS)
"$cart" list
```

Allow 18 MiB for the standard kit or 50 MiB for the SDK kit. Continue
only if both checks pass, the files fit and neither name is in use.
Back up existing files first, especially a writable EFS. Upload the pair
to the ROMFS root and compare the copies read back from the cartridge.

```sh
(
    set -eu
    umask 077
    check=$(mktemp -d out/cart-check.XXXXXX)
    for ext in efs z64
    do
        file="$name.$ext"
        "$cart" push "$kit/$file" "$file"
        "$cart" pull "$file" "$check/$file"
        cmp "$kit/$file" "$check/$file"
    done
)
```

Leave `SHA256SUMS` on the host. Close USB ROMFS clients before booting.

For the standard kit, continue to [first boot](#first-boot).
For the SDK kit, [set the SDK boot variables](sdk/README.md#set-the-boot-variables).

### Standalone images

For `make rootfs65` the ROM and EFS have different base names.
Switch off the N64, put the cartridge in USB ROMFS mode, then run
these commands from the repository root.

```sh
cart="${N64CART:-$HOME/Work/N64/N64cart}/utils/usb-romfs"
rom=out/irix-dev65.z64
efs=out/dev/system-irix65/irix.efs
"$cart" list
```

Check that both files fit and their names are free. Back up existing
files, especially a writable `irix.efs`. In the same shell, copy and verify
each file in the ROMFS root.

```sh
(
    set -eu
    umask 077
    check=$(mktemp -d out/cart-check.XXXXXX)
    for source in "$efs" "$rom"
    do
        file=${source##*/}
        "$cart" push "$source" "$file"
        "$cart" pull "$file" "$check/$file"
        cmp "$source" "$check/$file"
    done
)
```

After both comparisons succeed, close USB ROMFS clients. Launch
`irix-dev65.z64` with the default root
`romfs://irix.efs` in the following steps.

## First boot

1. Open UART at **115200 8N1**, no local echo or flow control. Send CR for Enter.
2. Power on. Hold **B** to cancel autoboot if needed. In ROM Manager select
   `irix.z64` for the standard kit or the ROM you installed. Empty SRAM
   selects `romfs://irix.efs`. For other roots, set the [boot variables](ip64/bootenv.md).
   Leave cheats off and TV Mode on Auto, then press **A**.
3. At `IRIS console login:` use `user` or `root` and the initial password
   in `out/macos-efs/accounts/passwords` on the build host. Run `uname -a` and
   `df -k / /var`. Expect `IP64` and a separate RAM filesystem on `/var`.
4. Run `halt` as root. Wait for `IP64 halted` before switching off.
   `reboot` reloads the current ROM. RESET can leave a writable volume dirty.

With empty SRAM the standard kit can print `Kernname environment variable
not set` and still reach the login prompt. To load runtime symbols, set
`kernname=/unix` in the [boot variables](ip64/bootenv.md). Check UART for
`IP64 SRAM kernname=/unix` on the next launch.

If there is no `mlsetup` output, check UART, the Expansion Pak and the ROM.
For `romfs://irix.efs unavailable`, check the selected path and compare the
uploaded EFS with the host copy. For login problems check the
[consoles](ip64/console.md#login). For DHCP check the
[network interface](ip64/network.md#check-the-connection).

## Storage and devices

The root EFS starts read-only. Files in `/var` and `/tmp` disappear at
shutdown. By default the cartridge connects to a computer for Ethernet.
Choose USB host mode to use peripherals.

| Task | Guide |
| --- | --- |
| Choose a USB role, connect a hub or identify a peripheral | [USB on IP64](ip64/usb.md) |
| Log in on UART or TV, use a keyboard, mouse or gamepad | [Consoles](ip64/console.md) · [Joybus and USB HID](ip64/input.md) |
| Connect to a computer or Ethernet adapter | [Networking](ip64/network.md) · [Service startup](../docs/services.md) |
| Select a root, enable writes or check free space | [Boot settings](ip64/bootenv.md) · [EFS, RAM disk and swap](ip64/storage.md) |
| Access cartridge files or mount a disk | [ROMFS](ip64/romfs.md) · [USB storage](ip64/usb-storage.md) |
| Play sound on the 6.5 images | [IRIX Audio Library and mixer](ip64/audio.md) |

## Code and tests

[Build the kernel](ido/README.md), [configure lboot](lboot/README.md)
or [build on an Indy](native/README.md). For filesystem work, see
[EFS creation and inspection](efs/README.md).

QEMU tests use `qemu-system-mips64`, `timeout` and the toolchain's
`mips64-elf-gdb`, falling back to `gdb-multiarch`. Set `GDB` to override
the debugger. The [test harness](Makefile) uses a Malta
machine with a VR5432. Use [ares](ares/README.md) for the N64 boot path.

| Command | Coverage |
| --- | --- |
| `make test-cart test-varcomp` | Host tests for cartridge I/O, video, input, USB, RAM disk and swap |
| `make test-efs` | Kernel and probe EFS without installed IRIX files |
| `make test-user` | PID 1 and the UART shell with the minimal EFS |
| `make -j6 test` | Host and QEMU suites. Logs are in `out/ido-65/out/test-*.log` |

The boot path starts in [entry.s](entry.s) and [early.c](early.c).
See [IP64.c](ip64/IP64.c) for board setup, [ip64/](ip64/) for drivers
and [common/](common/) for kernel code shared with IP63.

# IRIX 6.5.7m for N64 and HexyCore

Both ports use a big-endian o32 kernel and an EFS root filesystem.
Build from the repository root on Linux or macOS. The default target is IP64.

| Platform | Hardware | Start here |
| --- | --- | --- |
| IP64 | Nintendo 64, Expansion Pak (8 MiB), N64cart | [Install and boot](n64/README.md) |
| IP63 | HexyCore on Tang Primer 20K Dock, 128 MiB, microSD | [Build IP63](hexy/README.md) · [Boot from microSD](hexy/TANG.md) |

[Set up Linux or macOS](docs/building.md) · [Choose an image](docs/images.md) ·
[Build the full SDK](docs/full-sdk.md) · [Manage services](docs/services.md)

## Build

Put the original IRIX 6.5.7m source tree in `orig/` and prepare the
[host toolchain](docs/building.md). Keep SGI files and generated images
private. Run the commands below from the repository root.

### IP64

The default kit contains a 16 MiB [multiuser EFS](n64/efs/README.md#inputs)
and its matching ROM. Make builds the system from source without installed
IRIX files or SDK media. Run `make` to package the kit, or build and
[check the image](n64/dev/README.md#check-an-image) together.

```sh
make -j6 cart-kit check-rootfs65
```

[Install and verify](n64/README.md#install-on-n64cart) `irix.z64` and
`irix.efs` together from `out/macos-efs/n64cart/`.
For the same system without cartridge packaging use
[`make rootfs65`](n64/dev/README.md#irix-65).

### IP63

Place the HexyCore sources in `../pmax` or set `PMAX` to their directory. Prepare the
[full SDK inputs](docs/full-sdk.md#inputs). Build the SDK once, then use it
to [build the IP63 image](hexy/README.md#build-on-linux-and-macos).

```sh
make -j6 usb-rootfs65
make -j6 ip63-rootfs65
```

After IP63 kernel changes, rerun only the second command. To build and
compare the image with the SDK in one step, use `make -j6 ip63-check-rootfs65`
in place of `make -j6 ip63-rootfs65`.

`out/ip63/multi/root.efs` is the 1 GiB partition image for the Dock.
Use [RAM rescue](hexy/rescue/README.md) to update an existing EFS over
Ethernet. [Boot with `rootrw=1`](hexy/TANG.md#boot) for a writable root.
`make ip63` alone produces a small test image with a passwordless root account.

## Login

The first multiuser build saves the initial `root` and `user` passwords in
`out/macos-efs/accounts/passwords`. IP63 inherits the SDK accounts.
Keep this file private and use an isolated network because Telnet and FTP
send passwords in clear text.

## Hardware and administration

| Task | IP64 | IP63 |
| --- | --- | --- |
| Configure boot | [N64cart boot settings](n64/ip64/bootenv.md) | [BIOS and microSD](hexy/TANG.md#boot) |
| Use peripherals | [USB modes and devices](n64/ip64/usb.md) · [Input](n64/ip64/input.md) · [Audio](n64/ip64/audio.md) | [Display, PS/2 and sound](hexy/ip63/devices.md) |
| Access the system | [Consoles](n64/ip64/console.md) · [USB Ethernet](n64/ip64/network.md) | [Login and Ethernet](hexy/TANG.md#log-in-and-check-the-system) |
| Manage storage | [EFS and swap](n64/ip64/storage.md) · [ROMFS](n64/ip64/romfs.md) · [USB disks](n64/ip64/usb-storage.md) | [SD and EFS](hexy/ip63/storage.md) |
| Troubleshoot | [First boot](n64/README.md#first-boot) · [USB detection](n64/ip64/usb.md#identify-a-device) | [Dock diagnostics](hexy/tang/README.md) · [EFS recovery](hexy/ip63/recovery.md) |

## Development

* [Build and check the kernel](n64/ido/README.md) or [build on an Indy](n64/native/README.md).
* Test IP64 in [QEMU](n64/README.md#code-and-tests) or [ares](n64/ares/README.md).
  Test [IP63 in Verilator](hexy/README.md#test-in-verilator).
* [Compile a program in IRIX](n64/dev/README.md#compile-in-irix) or
  [build and run the SDK demo `onetri` on the N64](n64/sdk/README.md).

## Clean build

**`make clean` deletes everything in `out/` and `build-indy/` for both ports.**
First move any passwords, SD card backups and installation media you need
to a private location outside these directories.

Run the command from the repository root on Linux or macOS. It also removes
Python caches in the root, `n64/` and `hexy/`. It leaves `orig/` and external
tools intact.

The next multiuser build generates new passwords. Make downloads IDO and
Open64 again as needed. For [ares](n64/ares/README.md), run `make ares-fetch`
again if you use `out/ares/`.

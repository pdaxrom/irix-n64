# IRIX 6.5.7m on HexyCore IP63

The Tang Primer 20K Dock runs a 96 MHz MIPS II core with 128 MiB of DDR3.
IRIX uses the big-endian o32 ABI. For the board, use the **multiuser image**
with IDO 7.1, SDK 2.0L and two terminals. If your card is ready,
[boot from microSD](TANG.md#boot).

| Task | Guide |
| --- | --- |
| Choose and prepare an image | [IP63 images](../docs/images.md#ip63) · [Build](#build-on-linux-and-macos) · [Prepare microSD](TANG.md#microsd-and-bios) |
| Use the Dock | [Login and network](TANG.md#log-in-and-check-the-system) · [Devices](ip63/devices.md) · [SD and EFS](ip63/storage.md) |
| Maintain a card | [Update EFS over Ethernet](rescue/README.md) · [Recover after a reset](ip63/recovery.md) |
| Diagnose and develop | [Dock diagnostics](tang/README.md) · [Kernel targets](#kernel-development) · [Verilator](#test-in-verilator) |

## Build on Linux and macOS

Prepare the [host tools](../docs/building.md) and the prerequisites for
[IRIX 6.5 user programs](../n64/dev/README.md#irix-65). Install Python 3.11
or later. Place the HexyCore sources in `../pmax` or run
`export PMAX=/path/to/HexyCore`. Run the following commands from the
repository root.

1. Build the [full SDK](../docs/full-sdk.md#inputs) with `make -j6 usb-rootfs65`.
   Skip this step if you built `irix.efs` and `root.proto` together in
   `out/dev/usb-irix65/` from the current sources. Set `IP63_FULL_SDK`
   if the files are in another directory.
2. Run `make -j6 ip63-rootfs65` to build the IP63 image. To include
   the comparison with the SDK, run `make -j6 ip63-check-rootfs65` instead.

The result is `out/ip63/multi/root.efs`, a 1 GiB EFS partition image.
The [builder](efs/full.py) takes programs, accounts and service startup
settings from the SDK and installs the IP63 kernel, device nodes and
network configuration for `te0`. The [image check](efs/check-multi.py)
also verifies permissions, links, `/unix` and the
[service startup flags](TANG.md#service-startup).

To disable Telnet and FTP in a new image, run
`make -j6 usb-rootfs65 CHKCONFIG_OFF=inetd` in step 1, then rebuild IP63.
The build runs entirely on the host. For a new installation,
[prepare microSD and boot](TANG.md). To update an existing partition
on the board, use [RAM rescue](rescue/README.md).

## Kernel development

| Command | Result |
| --- | --- |
| `make ip63-host-test` | Test arithmetic, SPI, SD DMA, audio and keyboard support without building IRIX |
| `make ip63-kernel` | Build the ELF kernel with symbols in `out/ip63/out/unix.ip63` and the map in `out/ip63/kernel.map` |
| `make ip63-check` | Build a minimal EFS, run host tests and check the ABI, instructions and image contents |
| `make ip63-rootfs65` | Build the 1 GiB multiuser image from an existing full SDK |
| `make ip63-check-rootfs65` | Build the same image and compare its files and links with the SDK |
| `make ip63-rescue` | Build the [RAM rescue image for EFS updates over Ethernet](rescue/README.md) |
| `make ip63-rescue-test` | Test transfers and acknowledgments without a board |

`make ip63` builds a 16 MiB **test image** at `out/ip63/root.efs`.
It uses `out/ip63/out/unix.sd` as `/unix`. The root password is empty.
Use this image only on an isolated test system. You can run `ip63-check`
without the full SDK.

## Source code

The [build rules](ido/board.mk) adapt the shared IP64 patches in the
working copy. See [patches/](patches/) for MIPS II changes. The kernel
starts at `0x80020000` in [entry.s](entry.s) and parses BIOS parameters
in [early.c](early.c). [slots.sh](ido/slots.sh) sets the offset of the
low word in each eight-byte register slot to +4.

See the [device and driver reference](ip63/devices.md) and
[SD transfer path](ip63/storage.md#sd-transfers) for the board interfaces.

## Test in Verilator

`make ip63-bundle-peripherals` creates `out/ip63/peripherals.tgz` with a
minimal EFS. Unpack it into an empty directory on a Linux host with
Verilator, g++, GNU Make, mtools and Python. In the HexyCore source
directory, run `make sim` and `make -C bios both`.

By default, the test reads the ROM from
`$WORKSPACE/build/tang-dock/firmware/monitor.hex` and the big-endian BIOS
from `$PMAX/build/bios/HEXYBE.BIN`. If you set `OUT` when building HexyCore,
set `TANG_OUT` to the same directory. Set `VERILATOR_INCLUDE` if the
Verilator headers are outside
`~/Work/FPGA/toolchains/tang-sim/usr/share/verilator/include`.

In the unpacked directory, use absolute paths for the HexyCore sources
and the RTL build workspace.

```sh
export PMAX=/path/to/HexyCore
export WORKSPACE=/path/to/rtl
bash run.sh prepare
bash run.sh mixed
```

During card preparation and before each run, the [image check](tests/image.py)
compares the BIOS on the card byte for byte with the current `HEXYBE.BIN`
from HexyCore. Repeat `bash run.sh prepare` after rebuilding the BIOS.

`mixed` tests the UART, display, PS/2, audio and 100 Mbit/s Ethernet.
[run.sh](tests/suite.sh) also supports `bare` without PS/2 or networking,
`local` with a keyboard, mouse and 10 Mbit/s Ethernet, and `key100` with
a keyboard and 100 Mbit/s Ethernet but no mouse.

Each run creates a directory named after the mode containing `uart.log`,
`events.log` and `rtl.log`. The [verifier](tests/verify.py) prints
`PASS IP63` on success. Use `card.img` only with the simulator.

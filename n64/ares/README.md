# Test IP64 in ares

The headless runner boots the N64 PIF, IPL3 and kernel with 8 MiB RAM.
It models N64cart, UART, flash and USB devices. Tests use local disk
images and simulated peers. No cartridge or Indy is required.

## Setup

Use a C++20 compiler, Git, the [host toolchain](../../docs/building.md)
and the [installed files](../efs/README.md#inputs) for the minimal image.
Run from the repository root.

```sh
make ares-fetch
make -j6 ares-test
```

Run `make ares-fetch` whenever `out/ares/` is missing, including after
[`make clean`](../../README.md#clean-build). If you already have the revision
pinned in the [Makefile](Makefile), set `ARES` to that checkout instead.
The build applies [headless.patch](headless.patch) to private copies.

## Choose a test

Run `make` with a target below. USB tests need the default interrupt-driven
kernel. Targets for the [6.5 system and SDK](../dev/README.md) use their
own images and prerequisites.

### Boot, consoles and cartridge

| Target | Coverage |
| --- | --- |
| `ares-test` | Minimal UART shell with polling, interrupts and shared USB interrupt |
| `ares-multi` | UART and TV login, [Joybus](../ip64/input.md#joybus) and all four video modes |
| `ares-commands`, `ares-initstate`, `ares-ftp` | Console commands, root mode in `/etc/mtab`, `chkconfig` across reboots, boot modes and FTP |
| `ares-io`, `ares-uart` | Cartridge I/O faults and UART input during reads |
| `ares-romfs`, `ares-power` | Root selection, writes, warm reboot, shutdown and RESET |

Limit a multiuser run with `make ares-multi ARES_VIDEO=320x240 ARES_DEPTH=16`.

### USB

| Target | Coverage |
| --- | --- |
| `ares-net` | DHCP, DNS, routes and ping on the simulated [CDC ECM computer link](../ip64/network.md#connect-to-a-computer) |
| `ares-usbhost` | [Roles](../ip64/usb.md#choose-a-role), hubs, reconnects, RTL8150 and CDC ECM host adapters, disk and volume tests |
| `ares-hid` | [USB keyboards, mice and gamepads](../ip64/input.md#usb-hid), direct and hub connections |
| `ares-umass` | Block I/O through a hub, error recovery, PI DMA and PIO fallback |
| `ares-volumes` | FAT, EFS and swap on [USB storage](../ip64/usb-storage.md) |
| `ares-usbroot` | Boot from an [EFS copied from the cartridge](../ip64/usb-storage.md#copy-an-existing-sdk) |
| `ares-usb-full` | Boot and exercise the [full SDK on USB](../../docs/full-sdk.md) |

For disk administration commands in a 6.5 SDK shell use
`make IRIX65=1 ares-sdk-volumes`.

### System, audio and development images

| Target | Coverage |
| --- | --- |
| `ares-rootfs65` | Standalone 6.5 shell and login after a read-only restart |
| `ares-audio` | [Audio playback, mixer and DAC output](../ip64/audio.md#application-notes) |
| `ares-dev65`, `ares-libm65` | Installed headers, C compiler, math library and object tools |
| `ares-sdk65` | [SDK ROM builds](../sdk/README.md) on 6.5 |
| `ares-dev`, `ares-sdk` | 6.2 compiler and SDK images. Add `COMPILER=mipspro73` to select MIPSpro |

## Diagnose a failure

* Check `out/ip64-ares/` for UART (`.log`), emulator state (`.trace`) and
  framebuffer captures (`.png`). ROMFS tests write to `out/dev/romfs-test/`.
  Compiler tests write to the corresponding `out/dev/` image directory.
* Set `ARES_MODES=U` for the shared USB interrupt, `I` for UART interrupts
  or `P` for polling. The [checks](check.awk) inspect both UART and trace.
* To reuse `out/my-build.z64` and `out/my-build.elf`, run
  `make ares-test ARES_IMAGE=my-build EFS=/path/to/irix.efs` with a
  matching minimal image. The test drives the single-user shell.

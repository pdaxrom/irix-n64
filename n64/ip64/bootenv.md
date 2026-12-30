# N64cart boot settings

The [standard kit](../README.md) boots with empty SRAM. To override defaults,
select **SRAM 1 Mbit** in ROM Manager and edit the IP64 Boot Env for that ROM.

* **Env** injects `/saves/<rom>.env` at launch. For `irix-sdk.z64` the file
  is `/saves/irix-sdk.env`. Check UART for `bootenv: injected`.
* **Off (.sra)** uses the header stored in the SRAM save.
* **Clear** zeroes the header in memory and restores defaults.

After editing a file through `/romfs/saves`, run `sync && halt`, wait for
`IP64 halted`, then power cycle and launch from the manager. A warm
`reboot` reuses the live SRAM contents.

## Options

| Key | Default | Values and effect |
| --- | --- | --- |
| `root` | `romfs://irix.efs` | File under ROMFS, e.g. `romfs://dev/sdk.efs`, or [USB block partition](usb-storage.md#booting-from-usb) in host mode |
| `rootrw` | `0` | `1` requests a writable remount after the [EFS check](romfs.md#checking-the-root-at-boot) |
| `rootatime` | `0` | `1` enables automatic access-time updates on writable EFS |
| `rootdelay` | `0` | Seconds to pause before selecting either root |
| `rootwait` | `15` | Seconds to wait for USB discovery after the delay. `0` checks once, `forever` waits indefinitely |
| `kernname` | Image dependent | `/unix` for a matching ELF inside EFS. Omit for 4 MiB test images |
| `initstate` | Image default | `2` for [multiuser](console.md), `s` for a maintenance shell on UART |
| `usbmode` | `device` | `device` for CDC ECM, `host` for peripherals, `off` to disable USB |
| `videotiming` | `320x240` | `320x240` progressive or `640x480` interlaced |
| `videodepth` | `16` | `16` for RGBA5551 or `32` for RGBA8888 |

To boot the SDK image with more free RAM, use the following settings.
Log in with the root password on UART. DHCP, Telnet and TV login stay off.

```text
root=romfs://irix-sdk.efs
initstate=s
```

A valid root path that cannot be opened stops boot. A malformed record,
duplicate supported key, invalid root prefix, invalid wait time or a value
outside `0` and `1` for `rootrw` or `rootatime` discards the whole record.
Unknown keys are ignored.

## USB mode

For `device` connect the cartridge to the computer before launch.
For `host` power down, disconnect the computer from the cartridge USB port
and use a powered adapter or hub with isolated VBUS. The cartridge supplies
no switched 5 V. Prevent backfeeding from external power. UART is separate.

USB requires cartridge passthrough and the default build with `CART_USB=1`.
`CART_POLL=1` selects a polling UART and disables USB because they share
the cartridge interrupt.

## SRAM layout

The [decoder](bootenv.c) reads the first 512 bytes once. In N64 byte order,
[the record](bootenv.h) contains `IP64ENV1`, a big-endian 32-bit length,
a big-endian CRC-32 of the payload and up to 496 bytes of printable ASCII
`name=value` strings. End each with NUL and add one final NUL. Include both
terminators in the length. The manager reverses each four-byte word of
the on-disk save. Preserve the rest of the save. Run `make test-cart` to
check encoding and fallback behavior.

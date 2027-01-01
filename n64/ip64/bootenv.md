# N64cart boot settings

The [standard kit](../README.md) boots with empty SRAM. To override defaults,
highlight the ROM in ROM Manager and open **Start → ROM Options**. Select
**SRAM 1 Mbit** and highlight **IP64 Boot Env**. Use **Left/Right** to
select **Override (.env)**. **A** opens the variable editor. In ROM Options,
press **B** to save and return. **Z** cancels the changes.

Set the mode separately for each ROM, even if its `.env` file is already
on the cartridge. For example, if the SDK tries to mount `romfs://irix.efs`
instead of `romfs://irix-sdk.efs`, check the override mode and the
`bootenv: injected` message on UART.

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
| `root` | `romfs://irix.efs` | File under ROMFS, e.g. `romfs://dev/sdk.efs`, or [USB block partition](usb-storage.md#select-the-usb-root) in host mode |
| `rootrw` | `0` | `1` requests a writable remount after the [EFS check](storage.md#checking-the-root-at-boot) |
| `rootatime` | `0` | `1` enables automatic access-time updates on writable EFS |
| `rootdelay` | `0` | Seconds to pause before selecting either root |
| `rootwait` | `15` | Seconds to wait for USB discovery after the delay. `0` checks once, `forever` waits indefinitely |
| `kernname` | Image dependent | `/unix` for a matching ELF inside EFS. Omit for 4 MiB test images |
| `initstate` | Image default | `2` for [multiuser](console.md), `s` for a maintenance shell on UART |
| `usbmode` | `device` | [USB roles](usb.md#choose-a-role) include `device` for CDC ECM, `host` for peripherals and `off` to disable USB |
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

The default role connects to a computer for Ethernet. Before selecting
`usbmode=host`, power down and disconnect the computer. Follow the
[power and wiring instructions](usb.md#connect-peripherals) to avoid
backfeeding. Check the [supported devices](usb.md#supported-devices-in-host-mode)
and [USB inventory](usb.md#identify-a-device) after boot.

## SRAM layout

The [decoder](bootenv.c) reads the first 512 bytes once. In N64 byte order,
[the record](bootenv.h) contains `IP64ENV1`, a big-endian 32-bit length,
a big-endian CRC-32 of the payload and up to 496 bytes of printable ASCII
`name=value` strings. End each with NUL and add one final NUL. Include both
terminators in the length. The manager reverses each four-byte word of
the on-disk save. Preserve the rest of the save. Run `make test-cart` to
check encoding and fallback behavior.

# N64cart boot environment v1

Use the 1 Mbit SRAM save mode (131072 bytes) for an IP64 ROM. Reserve
bytes 0 through 511 for the structure in [bootenv.h](bootenv.h).
The kernel reads PI address `0x08000000` (KSEG1 `0xa8000000`) once before
starting USB. It never writes SRAM. Leave the other 130560 bytes alone.

| Offset | Bytes | N64 memory order |
| --- | --- | --- |
| 0 | 8 | ASCII `IP64ENV1` |
| 8 | 4 | Big-endian payload length, including both final zero bytes |
| 12 | 4 | Big-endian CRC-32/ISO-HDLC of the payload alone |
| 16 | 496 | Printable ASCII `name=value` records, each terminated by zero, followed by one extra zero. Zero-fill unused bytes. |

N64cart Manager loads the 128 KiB `.sra` and reverses each group of four
bytes with `swap_save_buffer()`. The per-ROM IP64 Boot Env mode determines
what the manager puts into SRAM before calculating the save checksum.

* **Off (.sra)** keeps the header from the selected `.sra` file.
* **Env** (override) encodes `/saves/<rom>.env` into the first 512 bytes
  in memory at each launch. Look for `bootenv: injected` on UART.
* **Clear** zeroes the header in memory.

For example, editing `/romfs/saves/irix-ip64.env` in IRIX only affects
`irix-ip64.z64` in Override mode. Use the manager's SRAM editor for a
direct save. A binary update must preserve bytes 512 through 131071 and
use the word order of the on-disk save. After updating settings through
`/romfs`, run `sync && halt`, wait for `IP64 halted`, then power cycle
and launch the ROM from the manager. A warm reboot reuses live SRAM.

Use lowercase `kernname=/unix`. This is the path of the matching IRIX ELF
inside the guest. The ROM filename and the ROMFS root image are separate.
The IRIX runtime loader needs a matching symbol table to load modules.
Setting the variable alone does not supply that file. Version 1 accepts
one `kernname` (also spelled `Kernname`) starting with `/unix` and at most
99 characters in the value. The standard and development images supply the matching
`/unix`. Omit `kernname` for the 4 MiB single-user images.

The manager can pass the following independent settings through the same
record. The kernel calls IRIX `getargs()` before reserving the framebuffer
and looking up the selected EFS image.

| Key | Accepted values | Default and fallback |
| --- | --- | --- |
| `videotiming` | `320x240` progressive or `640x480` interlaced | `320x240` |
| `videodepth` | `16` for RGBA5551 or `32` for RGBA8888 | `16` |
| `root` | `romfs://` followed by the image path, up to 255 bytes including the prefix, or `/hw/disk/usb0pN` in host mode | `romfs://irix.efs` |
| `rootrw` | `0` keeps EFS read-only. Only `1` requests repair and a writable remount after the [boot check](romfs.md#checking-the-root-at-boot) | `0` |
| `rootatime` | `0` skips automatic access-time updates on the root EFS. `1` restores normal IRIX updates on a writable root | `0` |
| `rootdelay` | Seconds to pause before selecting the root device | `0` |
| `rootwait` | Maximum seconds to wait for the USB partition, or `forever` | `15` |
| `initstate` | `s` for single-user or `2` for multiuser | The image's `initdefault`, normally `2` |
| `usbmode` | `device` for CDC ECM, `host` for USB disks, hubs, Ethernet adapters and [HID input](console.md#usb-hid-input), `off` to disable USB | `device` |

Omit a storage key to use its default. For ROMFS the first path component
follows the second slash directly. An alternate image can live in a
subdirectory, for example `root=romfs://dev/sdk.efs`. A valid selection
that cannot be opened stops boot. See [ROMFS and EFS](romfs.md) before
enabling writes.

Unknown keys are ignored. Unsupported display values fall back individually.
Duplicate supported keys, bad framing, a failed CRC, an invalid root prefix
or size, invalid timing values or a value other than 0 or 1 for `rootrw`
or `rootatime` discard the entire record. See [display geometry and RAM use](console.md#video-modes).

## Waiting for root

IP64 mounts both cartridge and USB roots read-only first, even with
`rootrw=1`. The init script in the root image handles the transition to RW.

For a [USB root](usb-storage.md#booting-from-usb), set `usbmode=host` and
use the block partition path, for example `root=/hw/disk/usb0p2`. The slot
number is decimal without leading zeros. IP64 scans MBR slots 1–4 or
GPT slots 1–16.

* `rootdelay=N` pauses for N seconds before mounting either kind of root.
  USB enumeration can proceed during the pause.
* `rootwait=N` starts a separate timeout after that pause, only for USB.
  Boot proceeds as soon as the requested partition appears. `rootwait=0`
  checks once. Omitting the key gives the drive up to 15 seconds.
* A bare `rootwait` waits indefinitely. In the manager, add the key with
  an empty value or use `rootwait=forever`. Both appear as `forever` in
  the boot log.

Numeric values take one to seven decimal digits. Waiting covers device
discovery only. An invalid EFS still fails the mount.

## USB mode

Set one lowercase `usbmode` in the ROM's boot environment in N64cart
Manager. The setting takes effect at boot and is available through
`sgikopt("usbmode", ...)`. An absent or unrecognized value selects
`device` and preserves the other valid keys. A build with `CART_USB=0`
or a cartridge without USB passthrough cannot enable either role.

* `device` keeps the usual `IP64 UART=IRQ USB=on` banner and attaches
  `usbn0`. Connect the cartridge to the computer for CDC ECM networking.
* `host` gives the [root port driver](usbhost.c) exclusive control of
  the RP2040 USB block. UART, TV and local cartridge storage remain
  available. The computer's USB Ethernet link is unavailable.
* `off` leaves the controller disabled.

[Network startup](../efs/README.md#usb-networking) checks whether the
configured interface exists. It works independently of the USB role.

For a hardware test, shut down IRIX cleanly and turn off the N64 before
changing the wiring. Disconnect the computer from the cartridge USB port.
Use a separately powered adapter that routes D+, D− and ground to a
flash drive or the upstream port of a powered hub. The cartridge has no
switched 5 V output.
Use current-limited peripheral power and prevent backfeeding. Keep the
computer and external supply off the same VBUS. On the v3 USB-C board
R7/R8 are fixed 5.1 kΩ pull-downs. Check the adapter's CC and power
wiring before use. Software cannot change those resistors. The serial
UART is separate.

For example, keep the SDK image read-only during the probe.

```text
kernname=/unix
root=romfs://irix-sdk.efs
rootrw=0
usbmode=host
```

Boot with a drive attached or insert it after boot. Look for `USB=host`
and `usb0:` on UART. The kernel reads the first eight bytes of the device
descriptor, allocates a bus address, reads the full device descriptor and
selects the first configuration (up to 1024 descriptor bytes).
ReBSD's `uhub` reads the hub descriptor, powers the downstream ports,
resets connected devices and monitors the interrupt IN endpoint for
changes. Hub port numbers start at 1. The current ReBSD limits are eight
devices in total, including up to four hubs with up to eight ports each.
The controller operates at full or low speed.

### USB Ethernet adapters

Connect one full-speed adapter directly or through a powered hub before
booting with `usbmode=host`. Use a private LAN with DHCP. The multiuser
images start Telnet and FTP, both of which send passwords in clear text.
The [host driver](usbnet.c) supports the Realtek RTL8150 (`0bda:8150`)
and standard CDC ECM (`02/06/00`) interfaces. A phone or modem must
expose ECM in its first USB configuration with a Union descriptor,
a MAC string and bulk IN/OUT endpoints on the data interface. RNDIS,
CDC NCM, MBIM and other vendor protocols need separate drivers.
The 10/100 rating applies to the Ethernet port. The USB link runs at
full speed (12 Mbit/s) and shares the host worker with disk I/O.

Look for `usbn0:` and a MAC address on UART. The usual
[network scripts](../efs/README.md#usb-networking) start DHCP when
the configured interface exists. Check the interface and route with

```sh
lsusb -t
hinv -d usbn
ifconfig -v usbn0
netstat -inq
netstat -rn
```

Host mode starts with 16 KiB of TCP send space and 8 KiB of receive
space per connection. This keeps a typical TCP burst within the
16-frame TX queue and the eight-frame RX queue. The IRIX `ifconfig`
settings `sspace` and `rspace` override those defaults for new connections
and survive an unplug and replug. Device mode keeps its existing settings.

In `netstat -inq`, `drop` counts packets rejected by the full send queue.
An adapter transfer can also increment `Oerrs` with an empty queue.
Check the UART for `usbn0: bulk OUT` messages. They include the number
of bytes already transferred, total length, RP2040 SIE status and EPX
buffer control. A successful USB packet retry does not count as a lost
Ethernet frame. An RTL8150 reset affects only that adapter.

Disconnecting the adapter stops the interface. IRIX keeps the same
interface across reconnects. For the same adapter and a valid address
on the same LAN, run `ifconfig usbn0 up`. A first attachment after
network startup may require `/sbin/sh /etc/netstart dhcp` if Proclaim
is not already running.

### USB disks

For a flash drive the console reports VID/PID, interface
class/subclass/protocol and endpoint addresses. A full-speed SCSI
bulk-only interface with two usable bulk directions produces a
`usb0: mass storage SCSI bulk-only` line. Look for the separate
`umass:` line listing disk paths and capacity to confirm successful
SCSI initialization. Unplug and reconnect after an enumeration error.

The [disk driver](usbdisk.c) supports one whole disk on LUN 0 with
512-byte sectors and READ CAPACITY(10). Both nodes have mode 0600.

* `/hw/disk/usb0` provides buffered block I/O.
* `/hw/rdisk/usb0` provides raw I/O. Use byte offsets and lengths
  divisible by 512.

At attachment the driver scans MBR and GPT. Each supported partition
gets a pair of nodes such as `/hw/disk/usb0p1` and `/hw/rdisk/usb0p1`.
The kernel mounts the [selected USB root](usb-storage.md#booting-from-usb)
automatically. Mount other filesystems and enable swap explicitly. Sector zero of `usb0` is
the beginning of the physical disk. Writes there can overwrite the table.
Avoid concurrent raw and buffered access to the same sectors.
Follow the [USB storage instructions](usb-storage.md) to use FAT16,
FAT32, EFS or a swap partition and to remove the drive safely.
See the [emulated flash drive test](../ares/README.md#usb-host-test).

## Boot mode

The stock IRIX `init` reads `initstate` through `sgikopt` before using
[`/etc/inittab`](../efs/multi/inittab). The standard, IDO and SDK images
all default to level 2. Change the SRAM setting before starting the ROM.
Both modes use the same EFS file and the same root password from
`out/macos-efs/accounts/passwords`.

* Omit `initstate` or set `initstate=2` for normal services and independent
  [TV and UART logins](console.md).
* Set `initstate=s` for maintenance. Enter the root password on UART at
  the single-user prompt. The TV mirrors the console. No getty, DHCP
  client or Telnet server starts.

For example, boot the SDK image in single-user mode with these records.

```text
root=romfs://irix-sdk.efs
initstate=s
```

An unsupported level is ignored without losing the selected root.
A duplicate `initstate` invalidates the entire record. Omit this key on
the minimal 4 MiB test images, which have no multiuser login programs.

## Record examples

For example, a manager can build the high-resolution 32-bit record from
this C array. Its implicit final NUL terminates the list.

```c
static const unsigned char payload[] =
    "kernname=/unix\0videotiming=640x480\0videodepth=32\0";
```

Copy all `sizeof(payload)` bytes. The length is 50 (`00 00 00 32`) and
the CRC is `bb e2 83 fc`. The kernel prints each accepted record and
the effective mode, such as `IP64 VI 640x480i RGBA32`, on UART.

The following complete test record uses a 16-byte payload. Append 480 zero
bytes. The CRC uses reflected polynomial `0xedb88320` and initial and final
XOR `0xffffffff`.

```text
49 50 36 34 45 4e 56 31 00 00 00 10 25 44 d1 22
6b 65 72 6e 6e 61 6d 65 3d 2f 75 6e 69 78 00 00
```

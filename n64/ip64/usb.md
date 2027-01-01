# USB on IP64

The N64cart RP2040 can connect the N64 to a computer or drive peripherals.
Select one role at boot with [`usbmode`](bootenv.md#options). The
[USB ROMFS upload procedure](../README.md#install-on-n64cart) runs with
the console switched off, before IRIX starts.

## Choose a role

| `usbmode` | Connect the cartridge to | What IRIX provides |
| --- | --- | --- |
| `device` (default) | A computer | [CDC ECM Ethernet](network.md#connect-to-a-computer) on `usbn0` |
| `host` | A powered adapter or hub | USB peripherals, including [Ethernet adapters](network.md#use-an-ethernet-adapter) |
| `off` | No USB connection required | USB disabled. UART remains separate. |

To use a USB keyboard or disk and Ethernet together, choose `host` with
a powered hub and a supported network adapter. The computer link uses
`device` mode and cannot run at the same time.

## Connect peripherals

For `device` connect the cartridge to the computer before launch.
For `host` power down, disconnect the computer from the cartridge USB port
and use a powered adapter or hub with isolated VBUS. The cartridge supplies
no switched 5 V. Prevent backfeeding from external power. UART is separate.

USB requires cartridge passthrough and the default build with `CART_USB=1`.
`CART_POLL=1` selects a polling UART and disables USB because they share
the cartridge interrupt.

## Supported devices in host mode

| Device | Support | How to use it |
| --- | --- | --- |
| Hub | Low-speed and full-speed peripherals | [Inspect the USB tree](#identify-a-device) |
| HID keyboard | TV console and raw key state | [Keyboard input](input.md#usb-hid) |
| HID mouse | Buttons, relative motion and wheel | [Mouse input](input.md#usb-hid) |
| HID gamepad | Buttons, axes and hat | [Gamepad input](input.md#usb-hid) |
| Ethernet | One full-speed RTL8150 or CDC ECM adapter | [Configure `usbn0`](network.md) |
| Mass Storage | One full-speed SCSI Bulk-Only drive, LUN 0, 512-byte sectors | [Mount a volume](usb-storage.md#mount-a-data-volume) or [boot from USB](usb-storage.md#booting-from-usb) |

The [USB core limits](../vendor/rebsd/sys/usb/usb_limits.h) allow eight
device slots in total, including up to four hubs with up to eight ports
each. Interfaces, endpoints and pipes also have shared limits. USB audio
is unsupported. For playback use the [N64 Audio Interface](audio.md).

## Identify a device

After starting in host mode, check UART for
`usb0: N64cart RP2040 host, ReBSD USB stack`. On a multiuser image, run

```sh
lsusb
lsusb -t
hinv -t usb
```

`lsusb` lists vendor and product IDs. `lsusb -t` shows ports, hubs and
speeds. `hinv -t usb` reads the IRIX hardware inventory. A device can
appear here even if no driver supports its interfaces.

* If the tree is empty, check the boot role, power and cable. Look for
  `usb0:` messages on UART during connection.
* For a composite device, use the USB address and interface numbers in
  the UART log. Check [`hinv -t hid`](input.md#usb-hid) for input devices
  or [`ifconfig usbn0`](network.md#check-the-connection) for Ethernet.
* For a disk, [identify the partition](usb-storage.md#identify-the-partition)
  before use. Follow the [removal procedure](usb-storage.md#swap-and-removal)
  before unplugging a drive or its hub. Removing an active root causes a panic.

## Drivers and tests

The [host controller](usbhost.c) runs the ReBSD USB core in one service
thread. It registers the [hub](../vendor/rebsd/sys/usb/uhub.c),
[mass storage](../vendor/rebsd/sys/usb/umass.c), [Ethernet](usbnet.c)
and [HID](usbhid.c) drivers. [usbdisk.c](usbdisk.c) exposes raw and
block devices. [usbn.c](usbn.c) connects the selected Ethernet
transport to IRIX. The [inventory utility](../user/lsusb.c) reads
kernel records.

See [USB tests in ares](../ares/README.md#usb) for role selection,
reconnects, input, network and disk tests.

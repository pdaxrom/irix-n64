# IP64 keyboards, mice and controllers

Use a Randnet-compatible keyboard on Joybus or a USB keyboard in host
mode for the [TV console](console.md#login). UART uses its own terminal.
On a multiuser system `n64input list` probes Joybus ports 0–3 and lists
USB HID devices from the inventory.

## Joybus

Use the port index from `n64input list` in place of the example number.

| Device | Example port | Query |
| --- | --- | --- |
| N64 controller | 0 | `n64input joypad 0` |
| N64 mouse | 1 | `n64input mouse 1` |
| Randnet-compatible keyboard | 3 | `n64input kbd 3` |

Randnet and usb2n64 use the same US key positions as N64cart-manager.
Home, End and the arrow keys send terminal escape sequences. Use Ctrl+Up
and Ctrl+Down for Page Up and Page Down. F1 through F12 send VT-style
sequences. Left Alt and the GUI key alone produce no text.

## USB HID

Set [`usbmode=host`](usb.md#connect-peripherals) and check `lsusb -t`.
Use `hinv -t hid` to find the driver, USB address, interface number and
device path for each input function. One USB device can provide several
functions. Unit numbers run from 0 to 3 independently for each class.

| Device | Example path | Query | Result |
| --- | --- | --- | --- |
| Keyboard | `/hw/ukbd0` | `n64input ukbd 0` | Modifiers and pressed keys. Raw reads require root. |
| Mouse | `/hw/umouse0` | `n64input umouse 0` | Button state, accumulated motion and wheel deltas |
| Gamepad | `/hw/ugamepad0` | `n64input ugamepad 0` | Buttons, axes and hat |

Num Lock and Scroll Lock control the keyboard LEDs only. If a USB device
is visible in `lsusb` but has no HID entry, inspect the [USB interfaces](usb.md#identify-a-device)
on UART.

## Application interface

In the 6.5 SDK, read one [`struct ip64_hid_state`](include/sys/ip64hid.h)
from the device shown by `hinv`. Each read returns a native-endian
snapshot. Reading mouse state consumes the accumulated motion for all
readers.

See the [Joybus driver](joy.c), [HID driver](usbhid.c) and
[report parser](hidreport.c). Use `make test-hid` for host tests or
[`make ares-hid`](../ares/README.md#usb) for simulated USB devices.

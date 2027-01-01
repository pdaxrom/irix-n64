# HexyCore IP63 devices

After [booting IRIX on the Dock](../TANG.md#boot), run `hinv -v` for
the hardware inventory and `hxcheck stat` for driver counters. Connect
to UART B at 115200 8N1 to keep a console available during display tests.

## Terminals and input

Multiuser IRIX runs independent logins on `/dev/ttyd1` (UART B) and
`/dev/tport` (monitor and PS/2 keyboard). Applications can also read
PS/2 events from `/dev/kbd0` and `/dev/mouse0`. The [Dock example](../tang/io.c)
uses `poll` to read both devices and moves the framebuffer cursor.

## Display and audio

Use `/dev/fb0` for the framebuffer, cursor and blitter. The example
exercises 8-bit and 16-bit display modes and writes PCM samples directly
to `/dev/audio`. The multiuser image also provides `/dev/hdsp` for KDSP,
`libaudio` and `mixer`. Turn the volume down before running the
[device tests](../tang/README.md#test-the-devices).

## Network and storage

The Dock uses `te0` for Ethernet. Check [DHCP and login](../TANG.md#log-in-and-check-the-system)
before inspecting [link speed and RX DMA](../tang/README.md#ethernet).
For the microSD root, see [SD and EFS counters](storage.md#sd-and-efs-counters).
The diagnostic program reads both sets of counters through `/dev/hxctl`.

## Driver reference

| Interface | Implementation |
| --- | --- |
| SD and the EFS root, writable with `rootrw=1` | [SD driver](sd.c) · [SD transfers](storage.md#sd-transfers) |
| UART and display terminal | [STREAMS](../../n64/common/ipcu.h), [uart.c](uart.c) |
| `/dev/fb0`, cursor and blitter | [hxfb.c](hxfb.c) |
| `/dev/kbd0` and `/dev/mouse0`, PS/2 events | [hxinput.c](hxinput.c) |
| Direct PCM on `/dev/audio` or KDSP on `/dev/hdsp` | [hxpcm.c](hxpcm.c), [hxkdsp.h](hxkdsp.h) |
| Ethernet `te0` and RX DMA | [hxnet.c](hxnet.c) |

[hx.h](hx.h) defines the structures and ioctl requests. For examples,
see [hxcheck.c](../user/hxcheck.c) and the [Dock diagnostics](../tang/README.md).

The multiuser SDK installs the application header as `/usr/include/sys/hx.h`.
For simulated hardware, see [Test in Verilator](../README.md#test-in-verilator).

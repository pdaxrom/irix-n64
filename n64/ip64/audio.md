# IP64 audio output

The [IP64 Audio Library](../dev/irix65/libaudio) implements the playback
subset of the IRIX o32 AL interface. Both `make rootfs65` and
`make sdk-rootfs65` install the source-built `/usr/lib/libaudio.so.1`
and the `libaudio.so` link. Its only dynamic dependency is `libc.so.1`.
Neither image requires the SGI Digital Media runtime or the example package.

Up to four playback ports can share the N64 Audio Interface (AI) through
the analog AV output. Applications may open several ports or run in
separate processes. The library duplicates mono to both channels and
converts signed 8-, 16- and 24-bit samples, floats and doubles into the
KDSP ring format. The hardware output is signed 16-bit stereo.
Recording, events, sample timestamps, USB audio and Bluetooth are outside
the current playback implementation.

## Hardware inventory

Run `hinv -c audio` for all audio hardware, `hinv -t ai` for the N64
Audio Interface or `hinv -d n64ai -u 0` for unit zero. Add `-v` to see
the number of open playback ports and the master mute state.

```text
N64 Audio Interface (AI): N64AI, stereo 16-bit PCM, 44100 Hz, 4 KDSP ports
    KDSP mixer: 2/4 playback ports in use, master muted
```

The IRIX inventory identifies the hardware. [hinv](../user/aiinfo.c)
reads its playback parameters in one read-only query to the KDSP master
without opening a playback port. The rate is the nominal device setting
shared by all ports. If the master is unavailable, only the hardware name
is shown. Silent searches such as `hinv -s -t ai` use the inventory alone.

## Mixer

Both images include [`/sbin/mixer`](../dev/irix65/mixer.c). Run `mixer`
on either console to see the master level and the names, resource IDs,
mute states and stereo gains of all active ports. Use an ID from that
list in place of `259` below. A reopened port gets a new ID.

```sh
mixer
mixer -13             # set both master channels to -13 dB
mixer -6 -12          # set left and right separately
mixer -p 259 -inf 0   # silence the left channel of one port
mixer -p 259 0        # restore both port channels to unity
mixer -p 259 mute
mixer -p 259 unmute
mixer mute
mixer unmute
mixer 0
```

All local users with access to `/dev/hdsp` can adjust the mix. Master
settings last until reboot. Each port starts unmuted at 0 dB. KDSP adds
the signals at their selected levels and clips the final sum. For four
simultaneous full-scale signals, start with the master at −13 dB to
leave headroom. Mute keeps the queues moving and preserves their gains.
Changes take effect on the next block mixed. Audio already queued in
the hardware FIFO plays at the old settings.

AL 2 clients can enumerate `AL_PORTS` on `AL_SYSTEM` or the output device
with `alQueryValues`. Use `alGetResource(port)` to identify your own port.
`AL_GAIN` takes two 32.32 fixed-point dB values in left, right order.
KDSP rounds down to a 0.25 dB step between −63.50 and 0 dB. Use
`AL_NO_CHANGE` to preserve a channel or `AL_NEG_INFINITY` to silence it.
`AL_MUTE` controls both channels together. The device and `LineOut` share
the master settings. IP64 also exposes these controls on each port.
AL 1 clients can use `AL_LEFT_SPEAKER_GAIN`, `AL_RIGHT_SPEAKER_GAIN`
and `AL_SPEAKER_MUTE_CTL`. Speaker levels run from 0 (silent) to 255
(unity). Adjusting a legacy speaker level clears the master mute.

All ports share the output device's sample rate, as described in
`alResources(3dm)` and `alOpenPort(3dm)`. Read `AL_RATE` from
`AL_DEFAULT_OUTPUT` or the device ID. A port ID has no `AL_RATE`
parameter. On IP64, set the device rate before opening the first port.
A different rate is rejected until the last port closes. Applications
with a different source rate must convert their data before writing.
A fifth open fails with `AL_BAD_NO_PORTS`.

## Build a native application

The 6.5 SDK image installs [dmedia/audio.h](include/dmedia/audio.h),
the `audio.h` compatibility include and [sys/hdsp.h](include/sys/hdsp.h).
Run these commands in IRIX. Start with the TV volume low.

```sh
cd /var
TMPDIR=/var /usr/bin/cc -32 -mips2 -old_ld -O1 -o altone /sdk/altone.c -laudio -lm
./altone
```

[altone.c](../dev/irix65/altone.c) reads the current rate, opens a
4,096-frame mono queue, plays a 440 Hz sine for one second and waits
for the queue to drain. `make ares-dev65` compiles, links and runs this
example with the guest's IDO 7.1. The default clock gives
`altone played 44100 frames`.

[AL 2](../dev/irix65/libaudio/port.c) counts complete frames.
`alWriteFrames` takes interleaved data. `alWriteBuffers` accepts a
pointer and a stride in samples per channel. A null channel is silent.
The [AL 1 entry points](../dev/irix65/libaudio/legacy.c) count individual
samples, so 512 stereo samples passed to `ALwritesamps` are 256 frames.
The [export list](../dev/irix65/libaudio/exports) defines the 64 supported
entry points. The build checks it against the dynamic symbol table.

`alOpenPort(name, "w", 0)` requests 50,000 stereo frames, about 391 KiB
for the ring alone. For an 8 MiB N64, start with a smaller queue as in
`altone.c`. The queue and device are fixed once the port opens. The
application can change the sample format through `alSetConfig`. Use
`alGetFD` and `alSetFillPoint` to wait with `poll` or `select`.
Blocking writes sleep on the same descriptor when the ring is full.

## Run the SGI examples

Use the [IRIX 6.5 build prerequisites](../dev/README.md#irix-65-source-build)
and the project's pinned ares checkout. This test alone extracts C
examples from `dmedia_dev.idb` and `dmedia_dev.src`. Override
`DMEDIA_DEV` if the package prefix differs from
`$(INST_ROOT)/IRIX/irix65x/devl/dist/dmedia_dev`.

```sh
make -j6 ares-audio INST_ROOT=/Volumes/Distr/IRIX/inst
make -j6 ares-audio ARES_VIDEO=640x480
```

`make audio-test-rootfs` builds the ROM and test image without starting
ares. The pair is `out/irix-dev65.z64` and `out/audio/test.efs`. The
16 MiB EFS uses the test accounts. The build links the unmodified SGI
example sources using IDO 7.1, the IP64 AL headers, startup objects and
source-built libraries. All three image targets compare the installed
library with the local build byte for byte.

To check binary compatibility, pass `AL_CLIENTS=/absolute/path/to/bin`
to `make ares-audio`. Supply previously linked o32 copies of `printdevs`,
`getrate`, `concert_a`, `setrate` and `alstereo` in that directory.
The build still compiles `getgain` from the SGI examples and `almix`
from this tree. The EFS uses the current library and kernel.

The test logs in over the emulated UART on an 8 MiB NTSC N64 and runs
the following commands in order.

```sh
hinv -v -c audio
printdevs
getrate N64AI
concert_a
setrate N64AI 48000
hinv -d n64ai -u 0
alstereo
mixer -6 -12
getgain N64AI
mixer 0
almix
```

* `hinv` follows the device rate from 44,100 to 48,000 Hz. During
  `almix`, a separate `hinv -v -t ai` process sees 32,000 Hz, one open
  playback port and a muted master.
* `printdevs` enumerates `N64AI` and its `LineOut` interface. `getrate`
  reports the requested rate and the master clock divider.
* SGI's `concert_a` plays five seconds of a 441 Hz mono sine wave at
  44,100 nominal frames per second. The test checks all 220,500 frames
  against the sine wave, including channel duplication and exact length.
* SGI's `setrate` selects 48,000 Hz. The project probe
  [alstereo](../tests/alstereo.c) reopens the output by resource ID
  and sends 8,192 distinct stereo frames through a 4,096-frame queue.
  The test checks left and right samples independently across AL 1,
  AL 2, strided buffers, 16- and 24-bit PCM, float and double writes.
  It also checks a rejected rate, port discovery, fill points and
  a short first write followed by a one-tick pause.
* SGI's `getgain` reads both levels set by `mixer`. The project probe
  [almix](../tests/almix.c) checks 11,264 frames at nominal 32 kHz,
  covering four overlapping ports, cancellation, clipping, gain and
  mute, port reuse during DMA and control from a different process.
  Four stereo ramps then exercise 16,384 frames at nominal 48 kHz
  with both port and master attenuation.

The [ares observer](../ares/audio.hpp) reads the DAC values after DMA
and before host resampling. It checks for silent gaps between transfers.
It saves the tone in `out/audio/concert_a.wav` at the emulated DAC rate.
The tone reaches full scale. Turn playback volume down before listening.
See `out/audio/run.log` for the UART session and `out/audio/run.trace` for
the DAC and VI checks. In 640×480 mode the test also checks that the VI
keeps switching fields during playback.

## Hardware check

On an 8 MiB NTSC N64 running the 48 MiB SDK image, IDO 7.1 compiled
`altone` and a two-port test in `/var`. The TV reproduced a 440 Hz tone,
400 Hz on the left, 700 Hz on the right, both tones in separate channels
and then both in the center. The master mute silenced the next interval.
Unmuting restored both tones. Each interval drained 70,560 frames per
port, including the muted interval.

With the master muted, two independent processes filled all four ports.
A fifth open returned `No audio ports available`. After both processes
drained and closed their ports, `altone` reopened the device and played
44,100 frames. Both root and a regular user could query the active ports
through `hinv`.

## Kernel path

[KDSP](kdsp.c) implements the subset of the HDSP ioctl, mapping and
poll interfaces used by these clients. The `/dev/hdsp` link points to
`/hw/hdsp`. The master endpoint is `hdsp0master`. Each playback endpoint
from `hdsp0r1` through `hdsp0r4` has an independent ring and poll queue.
AL negotiates a two-channel ring even for mono
clients and handles the conversion to interleaved 24-bit samples in
32-bit words. The driver maps zeroed pages with the same D-cache color
as the user mapping. The 512 KiB limit per port includes the 16-byte header.
The queue used by `concert_a` occupies 87 pages, allocated on demand.

The producer advances its tail in shared memory. A one-tick IRIX callout
checks for data, tracks submitted buffers, publishes the consumer head
only as DMA retires and wakes writers waiting in `poll` or `select`.
Long writes publish up to 4,096 frames at once. When idle, KDSP waits
for one port to supply enough frames to fill both DMA slots or fill its ring.
The wait is bounded by one block of audio rounded up to the next tick
(three ticks at 44.1 and 48 kHz). This also lets short clips play
without requiring a second write. A running stream drains immediately.
An AI interrupt indicates FIFO space. The handler acknowledges it and leaves
the sample conversion to the callout. The final block can drain without
a further interrupt.

The [output operations](kdsp.h) separate port management from [AI](ai.c).
KDSP applies fixed-point gains to the 24-bit samples, adds them in
32-bit accumulators and writes saturated 16-bit stereo pairs directly
into two uncached 4 KiB AI pages. A single source at unity gain uses a
direct conversion path. Short or idle ports contribute silence. Each
port advances only by the number of its own frames in a completed DMA.
A transfer contains up to 1,022 frames to avoid
ending on an 8 KiB boundary. DMA lengths must be multiples of eight
bytes, so an odd final frame needs one frame of silence for alignment.
Closing a port discards its unsubmitted data and leaves other writers
running. Wait for `alGetFilled` to reach zero when the full tail matters.

AI accepts nominal rates of 22,050, 32,000, 44,100 and 48,000 Hz.
The board selects the nearest integer divisor of its TV clock. On NTSC
the 48,681,818 Hz clock gives divisors of 1,104 and 1,014 for the two
test rates. Ares truncates the resulting rates to 44,095 and 48,009 Hz.
No software resampling takes place in the kernel.

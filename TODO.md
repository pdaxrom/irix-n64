# IP64 TODO

## Native SDK builds

- [ ] Fix `nld` reservation failures when building `onetri.z64`
  through `make` on an 8 MiB N64 in multiuser mode.

### Reproduce the nld failure

Build with `make sdk-rootfs COMPILER=mipspro73 SDK_ROOTFS_KB=49152`.
The physical test used MIPSpro 7.30, N64 SDK 2.0L, USB Ethernet,
`rootrw=1`, 320×240 RGBA16, a 1 MiB dynamic `/var` and 1 MiB of logical
zram swap. Use the [SDK shell setup](n64/sdk/README.md#start-a-build-session-on-the-n64)
in a fresh directory under `/var`.

Copy `orig/eoe/cmd/deroff/deroff.c` into the working directory on the N64.
Repeat the build sequence from the failing session.

```sh
cc -32 -mips2 -old_ld -v -O2 -o deroff deroff.c
make -f /sdk/N64.mk bars.z64
make -f /sdk/N64.mk clean
make -f /sdk/N64.mk onetri.z64
```

All six `onetri` objects and `codesegment.o` built successfully. During
`makerom`, IRIX reported that `nld` ran out of logical swap space during
`brk/sbrk`. The linker exited with `FATAL 13: Out of memory`.
After the failure, `df -k /var` showed
753 KiB free. Retrying through `make` without the `deroff` files failed
at the same step.

### Workaround and verification

After `make` exits, keep the objects and run the last two recipe steps
directly in the same shell and directory, before building another target.

```sh
T=/usr/src/PR/demos/onetri
makerom -I"$T" -r onetri.z64 "$T/spec" &&
    dd if=/sdk/ipl3_compat.z64 of=onetri.z64 bs=64 skip=1 seek=1 conv=notrunc &&
    cksum onetri.z64
```

This succeeded without changing swap. The 45,296-byte ROM matched the
ares build byte for byte (`cksum` 3143357654) and passed the RSP/RDP and
VI buffer checks in ares.

Compare peak logical memory reservations during `nld` with and without
the parent `make` process. Check both a fresh boot and the build sequence
above. Verify repeated builds through the unmodified guest makefile on
hardware and compare the ROMs with those built by
`make ares-sdk COMPILER=mipspro73 SDK_ROOTFS_KB=49152`.

## N64 Kit 5.2 on o32

The [o32 NIFF tools](n64/dev/USB.md#niff-tools) replace the three
n32 programs. Keep the Kit paths and command lines compatible.

- [ ] Test `nt2nb` with indexed textures, palettes, external references
  and other exporters. Compare decoded values where `nb2nt` rounds floats.
- [ ] Extend `checknb2` beyond list and record headers to nested record
  tags and sizes. Exercise malformed data before handing it to `nb2nt`.
- [ ] Compare `nvf2bin` animation names and selector ranges on models
  with multiple clips. Test the result in the Kit viewer on hardware.
- [ ] Supply an o32 NIFF API for the Kit's `niffapi/sample.c`. The
  original `libnis.a` contains 26 n32 objects and is excluded.

## USB keyboard on the TV console

- [ ] Implement Num Lock for the numeric keypad. With Num Lock on,
  the keypad should enter digits and the decimal point. With it off,
  the corresponding keys should provide navigation, Insert and Delete.
  Keep arithmetic operators and keypad Enter working in both modes.
- [ ] Make Scroll Lock pause TV console output and resume it on the
  next press. Preserve pending output in order, keep the LED in sync
  with the pause state and leave the UART console independent.

## Investigation

### Audio sample-rate conversion (deferred)

- [ ] Evaluate conversion in the application before `alWriteFrames`.
  Keep the [mixer](n64/ip64/audio.md#mixer) on the IRIX AL model described
  in `alResources(3dm)`, `alOpenPort(3dm)` and `alParams(3dm)`. Every port
  on one device uses its clock. Applications should query `AL_RATE` on
  the output device. Keep the direct path for matching rates.

An experimental KDSP converter ran on an 8 MiB NTSC N64 in ares. It used
linear interpolation for upsampling and interval averages for downsampling.
The estimates below count emulated CPU cycles spent in `kdsp.o` during
playback as a fraction of the playback time. They exclude application
costs. Neither prototype is in the shipped kernel.

| Four stereo streams at 48 kHz output | First prototype | 32-frame batches with fixed-point reciprocals |
| --- | ---: | ---: |
| All inputs at 48 kHz | 34.9% | 23.5% |
| Inputs at 8, 22.05, 32 and 44.1 kHz | 70.1% | 35.3% |

The first version left a gap of 121 frames. Batching eliminated that gap
in the 48 kHz run. At 32 kHz output with 16, 22.05, 44.1 and 48 kHz
inputs, the first mismatch occurred at frame 2,560. Check whether a
writer blocked on one full ring before feeding the next. The cause
remains unconfirmed.

For a repeatable test, write 20 ms stereo ramps in turn to four
4,096-frame queues for 400 ms. Compare the DAC samples before host
resampling with an independent reference. Check phase continuity across
ring wraps, partial final blocks, simultaneous DMA and network activity,
and total CPU use on hardware. Use `make ares-audio` as the shared-clock
regression test.

### RTL8150 FTP and N64cart ROMFS throughput

V7 ran on an 8 MiB N64 with `usbmode=host`, a hub, the RTL8150 and
the SDK root mounted read-only. All 50 passive binary FTP round trips
through `/var/tmp` passed byte comparison with 512 KiB of random data.
IRIX reported zero interface errors, TX queue drops, TCP retransmitted
data packets and retransmission timeouts.

| V7 measurement (KiB/s) | Into N64 or local write | Out of N64 or local read |
| --- | ---: | ---: |
| FTP with default 8 KiB receive and 16 KiB send buffers | 161.1 | 248.2 |
| FTP with a 14 KiB receive buffer | 190.7 | 247.7 |
| TCP without file I/O, default buffers | 176.1 | 257.6 |
| RAM-backed EFS in `/var` | 3256 | 6320 |
| N64cart ROMFS | 18.0 | 73.2 |

For a 512 KiB upload, FTP to RAM takes about 3.2 s at the default rate.
Creating the ROMFS file took 0.20 s, writing it took 28.49 s and reading
it back took 7.00 s. The [local storage measurements](n64/ip64/romfs.md#local-storage-throughput-on-v7)
include the PI bus and driver overhead. The raw NOR speed remains unknown.

Work in priority order.

- [ ] **Measure and reduce SSI overhead.** ROMFS already batches catalog
  and map updates across 16 sectors per 64 KiB write. [The flash driver](n64/ip64/flash.c)
  still polls SSI for each byte over PI. Time the initial sector read,
  erase, page programming and verification separately. Prototype block
  reads and programming in N64cart firmware. Keep sector verification
  and SSI error handling. Compare the same 64 KiB writes and verify
  file contents, catalog and allocation map after the test.
- [ ] **Reduce receive latency.** During uploads, idle CPU time fell
  from 38% to 17% with a 14 KiB receive buffer. [Frame delivery](n64/ip64/usbn.c)
  waits one tick (10 ms) and the [USB worker](n64/ip64/usbdisk.c) can
  wait another tick after an empty poll. Measure each delay and ACK
  timing. Try delivering a bounded batch once PI is released and check
  that the hub and disk still get service.
- [ ] **Profile the transmit path.** During downloads, the N64 spent
  about 98% of CPU ticks in the kernel and less than 1% idle. Increasing
  the send buffer to 20 KiB gave no gain. [USB bulk transfers](n64/ip64/usbhost.c)
  split a 1514-byte frame into 24 packets and access DPRAM one word at
  a time. Measure packing, PI transfers and controller polling separately.
  Test PI DMA for full packets if the cartridge supports it. Check byte
  order, short packets and retransmissions.

For the [FTP comparison](n64/ip64/console.md#rtl8150-throughput-on-v7),
run `ifconfig usbn0 rspace 14336` before opening new connections.
This improved uploads by 18%. Mac data retransmissions rose from 10 to
18 over ten uploads. At 16 KiB the rate reached 196.2 KiB/s with 22
retransmissions in just five uploads. Restore the defaults with
`ifconfig usbn0 rspace 8192 sspace 16384`. Repeat the byte comparisons
and check both hosts' TCP counters after each change. Keep the V7
[NAK_POLL setting](n64/ip64/console.md#checking-the-nak-interval-on-hardware)
as the baseline. Removing it caused five IRIX timeouts in 452 downloads.

# Tang Primer 20K Dock diagnostics

For normal startup, see [Boot from microSD](../TANG.md).
See the [device reference](../ip63/devices.md) for the interfaces,
[SD and EFS counters](../ip63/storage.md#sd-and-efs-counters) for storage
and [EFS recovery](../ip63/recovery.md) for a card that fails to boot
after a reset. Run the Mac commands from the repository root.

## UART

The [serial logger](uart.py) opens UART B at 115200 8N1 and creates a new
directory for the raw stream (`rx.bin`) and event log (`events.jsonl`).
Substitute your port name.

```sh
umask 077
mkdir -p out/ip63
python3 hexy/tang/uart.py out/ip63/uart-01 /dev/cu.usbserial-PORT
```

Enter one JSON string per line, for example `"hinv -v\r"`. Type `close`
without quotes to end the session. The log includes everything you send,
including passwords. Keep it local.

## Ethernet

Run these commands on the local IRIX console before and after exchanging
packets with a host on your network.

```sh
/usr/etc/ifconfig te0
/usr/etc/netstat -in
hxcheck stat
```

* `speed` gives the link speed in Mbit/s. If it is zero, check the
  interface state, cable and switch port.
* `HX DDR` means HXD1 receives packets into DDR3 using 64 buffers of
  2,048 bytes each. Once the queue drains, `pub` and `done` should match.
  Check whether `faults` or `cancel` are increasing. `HX PIO` indicates
  reception without DMA.
* `HX RING missed` counts packets lost at the MAC. `HX RX qfull` counts
  software queue overflows and `nomem` counts mbuf allocation failures.

To renegotiate the link, run `/usr/etc/ifconfig te0 down` as root,
then `/usr/etc/ifconfig te0 up`. This interrupts network sessions.

## Test the devices

As root in IRIX, run `cd /var`, `stty -echo` and `cat > io.c`.
Enter `{"source":"io.c"}` in the logger. It sends [io.c](io.c) followed
by Ctrl+D. Restore echo with `stty echo`. Compare the output of `cksum io.c`
in IRIX with `cksum hexy/tang/io.c` on the Mac, then build and run the
test in IRIX.

Turn down the volume before running `./io`.

```sh
mkdir -p /var/tmp
TMPDIR=/var/tmp
export TMPDIR
/usr/bin/cc -32 -mips2 -old_ld -O0 -o io io.c
./io inventory
./io
```

Check the sound, color bars and cursor movement. Press and release the
**A** key and check both events. To test UDP, run
`python3 hexy/tang/udp.py MAC_IP TANG_IP` on the Mac and `./io MAC_IP`
in IRIX. Use two addresses on the same private /24 subnet.

## Card image

A local copy of the test partition with kernel 12292043 and the standard
`inetd` is stored in `out/ip63/tang11/inetd-sd/root.efs`. A fresh build
can place the same files in different sectors. Before updating individual
sectors, back up the card and verify the original sectors on that specific
card.

[preflight.py](preflight.py) checks the partition layout and FAT16 through
BOOTSD at 3,000,000 baud. Use `--o32` for a pair of BIOS images with o32
entry points. [stage-p20.c](../sd/stage-p20.c) and
[p20-update.c](../sd/p20-update.c) each target a specific pair of source
and destination images. Use `--plan` to check the update plan in memory.
Do not apply the same update twice.

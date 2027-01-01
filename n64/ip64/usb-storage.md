# USB storage on IP64

Set [usbmode=host](bootenv.md#usb-mode) and follow the
[USB power and wiring instructions](usb.md#connect-peripherals).
The [driver](usbdisk.c) supports one full-speed SCSI Bulk-Only drive,
LUN 0, with 512-byte sectors. Use a [6.5 image](../dev/README.md#irix-65)
for the disk utilities. Run administration commands as root.

For a new [full SDK installation](../dev/USB.md#install-on-usb), start
with the host-side instructions. For a disk already connected to IRIX,
[identify the partition](#identify-the-partition) before mounting,
copying or adding swap.

## Identify the partition

```sh
lsusb -t
hinv -t usb
fdisk -l /hw/rdisk/usb0
```

Check the layout and size before using any example below. `usb0` is the
whole disk. `usb0pN` selects primary MBR slot 1–4 or GPT slot 1–16.

| Operation | Path for partition 2 |
| --- | --- |
| `fstyp`, `fsck`, `mkfs`, `efscopy` on an unmounted partition | `/hw/rdisk/usb0p2` (raw) |
| `mount`, `swap`, boot root | `/hw/disk/usb0p2` (block) |

## Mount a data volume

For a FAT16 or FAT32 partition in slot 1, start read-only.

```sh
fstyp /hw/rdisk/usb0p1
fsck -n /hw/rdisk/usb0p1
mkdir /var/data
mount -r -t fat /hw/disk/usb0p1 /var/data
df -k /var/data
```

For EFS use `-t efs`. Omit `-r` for writes after checking the volume.
On USB, EFS defaults to 32 KiB logical blocks and submits sequential
buffered writes asynchronously in 64 KiB ranges. The on-disk format is
unchanged. Call `fsync` and check its result to wait for outstanding
writes and catch errors. Cartridge EFS and the RAM disk keep their
existing settings.

Writable FAT is shared by default. Use `-o uid=100,gid=100,umask=077`
to restrict the mount to `user`. FAT has no per-file Unix permissions.

## Booting from USB

The same IRIX 6.5 ROM on N64cart boots either root. Choose one way to
prepare the USB partition.

* For a new 1 GiB system, [install the full SDK](../dev/USB.md#install-on-usb)
  from the build host. If already written and verified, go straight to
  [Select the USB root](#select-the-usb-root).
* To migrate a cartridge installation, [copy an existing SDK](#copy-an-existing-sdk)
  from IRIX.

### Copy an existing SDK

Boot `root=romfs://irix-sdk.efs` with `rootrw=0` and `usbmode=host`.
Confirm the source and [identify the destination](#identify-the-partition)
before continuing.

Use a separate, **empty, unmounted EFS** partition. This example uses slot 2.
`efscopy` keeps the destination geometry and preserves source inode numbers.
It does not format the partition. Only on a confirmed expendable partition,
`mkfs -t efs /hw/rdisk/usb0p2` creates an empty EFS and destroys previous data.

```sh
S=/romfs/irix-sdk.efs
D=/hw/rdisk/usb0p2
fstyp "$D" && fsck -n "$D" && efscopy -n "$S" "$D"
```

If the dry run succeeds, copy and check the result.

```sh
efscopy -v "$S" "$D" && fsck -n "$D" && sync && halt
```

Wait for `IP64 halted`, then power cycle.

### Select the USB root

In ROM Manager, set the [boot variables](bootenv.md#options) for the
matching 6.5 ROM. Set `kernname` to the kernel file on the new root
(`/unix` for the SDK). Use the **block** partition you verified.
Replace `usb0p2` with your own partition in this example.

```text
usbmode=host
root=/hw/disk/usb0p2
rootwait=15
rootrw=0
```

Check UART for `IP64 root on /hw/disk/usb0p2` with the selected partition
number. [Log in](console.md#login) and run `df -k /`.
For persistent writes see [rootrw](storage.md#checking-the-root-at-boot).
If boot fails, select a working cartridge root manually and inspect the
unmounted USB partition. If you uploaded only the ROM, first install a
[separate bootable kit](../README.md#install-on-n64cart). There is no
automatic fallback.

## Swap and removal

Only use a **dedicated unused partition** for swap. IRIX may overwrite
it immediately. If slot 3 is reserved for swap, add it after compressed
RAM swap with `swap -a -p 1 /hw/disk/usb0p3`. Check `swap -l`.

* For a USB root, keep the drive and hub connected and powered until
  `IP64 halted`. Removing an active root causes a panic.
* For a data drive, close all files and leave mounted directories in every
  session. Remove any USB swap with `swap -d /hw/disk/usb0p3` and confirm
  it is gone from `swap -l`. Run `sync` and `umount /var/data` for the
  example mount. If any step fails, leave the drive connected and halt.

## Measure sequential I/O

At boot, `usb0: disk transfers using PI DMA` confirms that the driver
verified both directions against programmed I/O (PIO). PI DMA copies
aligned 64-byte disk data packets between RDRAM and the cartridge's USB
buffer. Short or unaligned packets use PIO. If a PI transfer times out
or reports an error, the driver copies that packet again using PIO and
stays in PIO mode until reboot. No cartridge firmware change is required.

On the writable [USB SDK](../dev/USB.md#boot-the-installed-image), copy [usbbench.c](../tests/usbbench.c)
to `/var` and run as root. Leave at least 8 MiB free on the root partition.

```sh
cd /var
TMPDIR=/var cc -32 -mips2 -old_ld -O0 -D_BSD_TIME -o usbbench usbbench.c
./usbbench file 8 2
./usbbench direct 4 3
./usbbench raw 4 2
```

The numbers are MiB per pass and pass count. Each dot is 1 MiB in 32 KiB
blocks. `file` and `direct` use a temporary file under `/root`. The write
total includes `fsync`. The `verified` rate includes comparing every block.
Use the `read` rate in parentheses to compare time in `read(2)` across
modes. `check` is the time spent verifying the data. `direct` bypasses
the file cache with `O_DIRECT`. `raw` only reads the USB root partition.

If a transfer fails, save the UART output and the pass, block and byte
offset from `usbbench`. The offset is relative to the test file. In the
kernel log, `lba` counts 512-byte sectors from the start of the USB drive.

* `umass0: bulk` reports the packet offset and RP2040 registers. A line
  ending in `recovered` means the transfer continued.
* `sense`, `asc` and `ascq` are hexadecimal codes returned by the drive
  after a failed SCSI command.
* `usb0: disk PI DMA failed, using PIO` reports a failure copying the
  packet between the console and the cartridge.

For emulated disk tests, see [USB in ares](../ares/README.md#usb).

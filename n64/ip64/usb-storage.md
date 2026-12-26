# USB storage on IP64

Select [`usbmode=host`](bootenv.md#usb-mode) in the ROM's SRAM settings.
Use the TV or UART console. The default `device` mode provides USB
Ethernet. In host mode the kernel can mount its root from a cartridge
image or an EFS partition on the USB drive. `rootrw` applies to the
selected root.

## USB inventory

On a multiuser image, run these commands as either user. They use the
IRIX hardware inventory and the descriptors the ReBSD USB stack already
read during enumeration. They do not reset the bus or open the disk.

```sh
lsusb
lsusb -t
hinv -t usb
hinv -t usb -u 2
```

`lsusb` prints the bus, device address, vendor and product IDs and USB
class. `lsusb -t` shows the parent hub, port and negotiated speed. For
example, the ares test connects a flash drive to port 3 of a hub.

```text
Bus 001
  Port 1: Device 001, Hub, 12M
    Port 3: Device 002, Mass Storage, 12M
```

The `hinv -u` filter uses the current USB address. Addresses can change
on reconnect. A class label comes from the device descriptor or a common
interface class and does not imply that a driver attached. In device
mode the host inventory is empty. Use `hinv -d usbn` for USB Ethernet.

## Device names

The [disk driver](usbdisk.c) supports one full-speed SCSI Bulk-Only drive
on LUN 0, directly connected or behind a hub. It uses READ CAPACITY(10)
and 512-byte logical sectors. Check the `umass:` lines at attachment for
the partition table, start sectors and lengths.

| Path | Meaning |
| --- | --- |
| `/hw/disk/usb0` | Entire disk, including the partition table |
| `/hw/disk/usb0p1` | First partition, starting at offset zero within that device |
| `/hw/rdisk/usb0p1` | Raw access to that partition with 512-byte aligned offsets and lengths |

The driver exposes the four primary MBR slots or the first 16 GPT slots.
Slot numbers start at one. The [ReBSD scanner](partition.patch) checks
GPT header and entry array CRCs and tries the backup if the primary GPT
fails validation. It scans again on reconnect and after a successful
table edit. A failed whole-disk write can leave the partition nodes
unavailable until the disk is rescanned or reconnected.

Other mounts and swap activation are manual. Confirm the layout independently
before writing. A partition number alone cannot identify its contents.
Keep raw writes away from mounted filesystems and active swap areas.

## Booting from USB

The kernel ROM stays on N64cart. IRIX can start PID 1 from a USB partition
even when there is no EFS image in ROMFS. The RAM-backed `/var` and
compressed swap still work without a USB swap partition.

### Copy a cartridge installation

Both `make rootfs65` and `make sdk-rootfs65` install `/sbin/efscopy`.
This example assumes a cartridge image named `irix-sdk.efs` and an
existing, empty 512 MiB EFS in GPT slot 2. Set these [boot variables](bootenv.md)
for the ROM, start IRIX and log in as root.

```text
usbmode=host
root=romfs://irix-sdk.efs
rootrw=0
```

Check the drive, partition boundaries and filesystem before proceeding.
Use the **raw** partition for the copy. Leave it unmounted.

```sh
S=/romfs/irix-sdk.efs
D=/hw/rdisk/usb0p2
fdisk -l /hw/rdisk/usb0
fstyp "$D"
fsck -n "$D"
efscopy -n "$S" "$D"
```

Stop if any check fails. The IP64 port of SGI `efscopy` takes one
read-only image and one clean, empty EFS partition made with `mkfs_efs`.
An empty `lost+found` is allowed. It keeps the destination geometry and
inode numbers from the source, so hard links survive and the extra space
is available to IRIX. It never formats or repartitions the drive.
`-n` checks metadata and simulates extent allocation without writing.
On a previously used partition, the inode areas of the bitmap can
contain allocation hints. Like phase 5 of SGI `fsck_efs`, the check
excludes those bits from the free data block count. It still checks
every allocated inode and rejects any unexpected directory entry or
busy data block. The copy clears the old hints in its new bitmap.
The copy repeats this check, marks the volume dirty before writing data
and publishes a clean primary superblock last.

```sh
efscopy -v "$S" "$D" && fsck -n "$D" && sync && halt
```

Wait for `IP64 halted` before turning off the console. Keep the cartridge
image for recovery.

### Select the new root

In the manager, change the same ROM's settings to the **block** partition.
Use the slot you checked above. Start read-only.

```text
usbmode=host
root=/hw/disk/usb0p2
rootrw=0
rootwait=15
```

Look for `IP64 root on /hw/disk/usb0p2` and `EFS root mounted read-only`.
Run `df -k /` to check the capacity. IRIX names the selected device
`/hw/disk/root`. To request writes, halt cleanly and set `rootrw=1` for
the next boot. The kernel prints `EFS root mounted read-write after check`
once the [startup check and remount](romfs.md#checking-the-root-at-boot) succeed.
Keep the drive and hub powered and connected until halt.
Removing the active disk causes a panic.

Use [rootdelay and rootwait](bootenv.md#waiting-for-root) for slow drives.
An unclean but bootable EFS can run `fsck` from its read-only root.
If the partition is missing, the superblock is invalid or the system
cannot run the checker, select the cartridge image explicitly with
`rootrw=0` and inspect the unmounted USB partition with `fsck -n`.
There is no automatic fallback. During a USB boot, `/romfs` remains
accessible and no cartridge image is protected as the active root.

## Disk utilities

`make rootfs65` and `make sdk-rootfs65` include the o32 tools in
`/sbin`. Use **raw** nodes for partitioning, formatting and checking.
Mount and swap still use **block** nodes. The kernel rejects raw writers
overlapping an open block device, including mounts and swap. A whole-disk
editor needs all partitions closed. Run checks on unmounted volumes.

These commands only read the disk. `fdisk -l` and `fdisk -p` select the
GPT reader when the MBR contains a protective entry. `fstyp` prints
`fat16`, `fat32` or `efs`. Use one partition per `fsck` invocation.

```sh
D=/hw/rdisk/usb0
fdisk -l "$D"
fstyp "${D}p1"
fsck -n "${D}p1"
```

The [build rules](../dev/irix65/disk/tools.mk) use ReBSD's MBR editor,
GPT editor and FAT utilities plus SGI's EFS formatter, EFS checker and
large disk I/O routines. `fdisk -g` calls `gpt`. Use explicit `-g -p`
to inspect GPT when the protective MBR is damaged. For a disk with an
existing primary MBR, `fdisk -g -m -n "$D"` checks whether migration
would leave room for both GPTs. Omitting `-n` writes the conversion.
The MBR editor refuses to overwrite a protective MBR. `gpt -r "$D"`
repairs GPT redundancy from a valid copy.

**The following examples destroy data.** Choose one layout on an idle,
expendable USB drive. Check the device path and capacity first. The MBR
editor takes sizes in KiB. For example, this creates a new MBR and one
64 MiB partition.

```sh
fdisk -w -n -t 0x0c "$D" 65536
mkfs -t fat32 "${D}p1"
```

Alternatively, on a disk of at least 47 MiB, this creates the test GPT.
GPT offsets and lengths are in 512-byte sectors. Use slots 1 through 16
on IP64. The third partition is reserved for raw swap and needs no
filesystem. Labels describe the intended use and do not format a volume.

```sh
fdisk -g -c "$D"
fdisk -g -a -b 2048  -s 73728 -l FAT32 "$D" 1
fdisk -g -a -b 75776 -s 2048  -l EFS   "$D" 2
fdisk -g -a -b 77824 -s 8192 -t 0657fd6d-a4ab-43c4-84e5-0933c84b4f4f -l SWAP "$D" 3
fdisk -g -a -b 86016 -s 8192  -l FAT16 "$D" 4
fdisk -l "$D"
mkfs -t fat32 -n DATA "${D}p1"
mkfs -t efs "${D}p2"
mkfs -t fat16 "${D}p4"
sync
```

`mkfs` requires an explicit type. `mkfs -t fat` lets `mkfs.fat`
choose the FAT width. `mkfs.fat -N` previews geometry. `fsck -n`
detects the format before starting `fsck.fat` or `fsck_efs`. To select
the checker manually, use `fsck -t fat -n` or `fsck -t efs -n`.
Only use `-y` after reviewing the read-only report and backing up the
data. The FAT checker returns 1 for corrected errors, 4 for outstanding
errors and 8 for operational failure. Run it again with `-n` to verify.
Large filesystems may need additional memory for the checker's maps.

### Physical N64 test

The drive on port 1 of the four-port hub reported 30,299,520 sectors.
The following layout is specific to this test drive. The 47 MiB ares
fixture uses the same slot order with smaller partitions.

| Slot | Start LBA | Sectors | Size in MiB | Use |
| --- | ---: | ---: | ---: | --- |
| 1 | 2,048 | 29,083,648 | 14,201 | FAT32, 8 KiB clusters |
| 2 | 29,085,696 | 1,048,576 | 512 | EFS |
| 3 | 30,134,272 | 131,072 | 64 | Swap, priority 1 |
| 4 | 30,265,344 | 32,768 | 16 | FAT16, 2 KiB clusters |

For this **empty** 512 MiB partition the format command was
`mkfs -t efs -n 32768 /hw/rdisk/usb0p2`. This limits inode table
space and checker memory. SGI's formatter rounded the request to 32,912
inodes across 34 cylinder groups. The empty filesystem had 520,019 KiB
available. The checker warns when free memory is below 8 MiB, which
always applies on this console. With only the built-in compressed swap
enabled, `fsck -n` completed all five EFS phases in 18.54 seconds on the
lightly populated volume. More files can increase memory requirements.

The same check took 1.52 seconds on FAT16 and 369.27 seconds on FAT32.
All three checks exited with status 0. After a write, FAT32 reported
1,815,947 free clusters through FSInfo on remount, matching the full
check. The `user` account verified a 30,988-byte file across all three
mounts with `cmp` before cleanup. The swap test covered enabling,
listing and removing the 64 MiB partition. It did not force paging on
physical media.

On the same 8 MiB console, `efscopy` transferred the 48 MiB IDO 7.1
and N64 SDK 2.0L image from the cartridge to the 512 MiB EFS partition
through the hub. The first test used a previously mounted partition
with only an empty `lost+found` and inode allocation hints in the bitmap.
The second test reformatted the same partition and ran the corrected
`/sbin/efscopy` directly from the cartridge image. On both runs,
`fsck -n` reported 844 files and 988,748 free blocks
(494,374 KiB). A separate read-only comparison checked the metadata of
all 844 allocated inodes and matched 51,309 data blocks byte for byte,
allowing for different physical extent locations. On a read-only mount,
`cmp` also confirmed that the copied `/unix` matched the cartridge kernel.

On the next launch, the cartridge supplied the kernel and the USB drive
supplied the root filesystem. With `usbmode=host`, `root=/hw/disk/usb0p2`
and `rootrw=0`, the default 15-second wait covered hub discovery.
The startup check found a clean EFS. IRIX reached the multiuser login
prompt and obtained a DHCP lease over the RTL8150 on the same hub.
`sgikopt root` returned `/hw/disk/usb0p2`, and `df -k /` reported
520,030 KiB of usable space with 494,374 KiB free. Only zram was active
as swap.

## Mounting filesystems

These examples use the [disposable ares disk](../ares/volumes.h).
Substitute the paths for your own preformatted drive.

| Device | Size | Use in the test |
| --- | ---: | --- |
| `usb0p1` | 36 MiB | FAT32 |
| `usb0p2` | 1 MiB | EFS |
| `usb0p3` | 4 MiB | Dedicated swap |
| `usb0p4` | 4 MiB | FAT16 |

Log in as root on the multiuser image. Use `mount -r -t` for read-only
access. The `fat` driver selects FAT16 or FAT32 from the boot sector.
EFS starts directly in its partition, with the superblock at relative
sector 1. The test partition contains no SGI volume header.

```sh
mkdir /var/a /var/b /var/c
mount -t fat /hw/disk/usb0p1 /var/a
mount -t fat /hw/disk/usb0p4 /var/b
mount -t efs /hw/disk/usb0p2 /var/c
df -k
```

After confirming the mounts in `df`, try a write and read-only remount.

```sh
echo IRIX32 >'/var/a/Long file name.txt'
sync
umount /var/a
mount -r -t fat /hw/disk/usb0p1 /var/a
cat '/var/a/Long file name.txt'
```

Use the same absolute mount point for `mount` and `umount` so the
entry in `/etc/mtab` stays current.

## FAT32 free space

The mount log reports the free cluster count and its source, either
`(FSInfo)` or `(scan)`. FAT32 uses the cached count only with valid
signatures, a plausible count and allocation hint, matching backup
count when configured and a clean active FAT without a recorded I/O
error. An unknown hint is allowed. Allocation always checks FAT entries.
FAT16 and volumes with missing or suspect counts use the full scan.
On the 36 MiB ares partition a cold mount reads four sectors with valid
FSInfo, compared with 568 for the original full scan.

On an 8 MiB N64, the same 30,297,439-sector FAT32 partition on a
`1005:b113` flash drive behind a `214b:7000` hub mounted read-only
in 64 ticks at 100 Hz, including fork and exec of `mount`. The earlier
full scan took about 50 seconds by the console clock. Both runs reported
14,886,872 KiB available. The first 64 KiB of the test file had the
same `cksum` after the change.

Before the first FAT update after a sync, the driver writes the unknown
count to the primary FSInfo. Sync updates the backup first and publishes
the primary last. A read-only mount leaves both copies untouched.
Matching but stale counts can still mislead `df`. Use `fsck -n` on an
unmounted partition for an independent count.

## FAT permissions and rename

Mounting still requires the IRIX mount privilege. A writable FAT mount
is shared by default. Any user who can reach the mount point can create,
change, rename and delete files, including files created by other users.
FAT stores no Unix ownership or mode bits. The driver reports owner and
group 0, directories as `0777` and files as `0666` by default.

The [source-built IRIX 6.5 cp](../dev/irix65/mv.patch) passes the source
mode to `creat`, as ReBSD does. Ordinary `cp` and `cp -r` work on both FAT
variants. The destination uses the mount permissions and may be more
widely accessible than the source. Choose the mount mask before copying
private files. Use EFS to preserve Unix permissions. An explicit
`chmod` on FAT returns `EOPNOTSUPP` and `cp -p` can report metadata
errors even if the data was copied. Check file contents with `cmp`.

Use `-o` to set the owner, group and permission mask for the entire
volume. Use decimal IDs and an octal mask. For example, on an unmounted
partition, this grants the SDK account `user` private access.

```sh
mount -t fat -o uid=100,gid=100,umask=077 /hw/disk/usb0p4 /var/b
```

That mount reports directories as `0700` and files as `0600`. Use
`umask=002` for group writes and public reads or `umask=022` for owner
writes and public reads. IRIX checks the caller's credentials and DAC
privileges. A read-only mount and the FAT read-only file attribute
continue to block writes even for root. Raw device permissions stay at
`0600`.

Files and directories can move between directories on the same volume.
An ASCII case change preserves the short alias. A rename can replace a
file or an empty directory of the same type. Open descriptors keep their
old contents after replacement or unlink until the last close. A move
into a directory's own subtree fails. Across volumes, `rename(2)` returns
`EXDEV` and the caller must copy the data.

## Additional swap

The SDK image starts with compressed RAM swap at priority 0. To add
lower-priority swap, use the block device of a **dedicated, unused
partition**. IRIX may overwrite its contents immediately. Never pass
the whole disk or a partition containing files to this command.

```sh
swap -a -p 1 /hw/disk/usb0p3
swap -l
```

The source-built IRIX 6.5 `swap` uses `libdisk` to check for overlapping
partitions. [The library](../dev/irix65/mountinfo.patch) first asks the
kernel whether the XLV volume manager is available. This avoids allocating
nearly 6 MiB of XLV buffers on IP64 before the new swap device is active.

The example adds 8192 blocks of 512 bytes. The IRIX pager addresses the
partition directly. No EFS file or mount point is needed.

## Safe removal

Close files and leave the mounted directories in all sessions. Remove
USB swap first if enabled. Confirm that the device has disappeared from
`swap -l`. Then sync and unmount each mounted filesystem.

```sh
cd /
swap -d /hw/disk/usb0p3
swap -l
sync
umount /var/a
umount /var/b
umount /var/c
```

Leave the drive and hub connected if any step fails. Free memory and
retry a failed swap removal or shut down with `halt` and wait for
`IP64 halted`. Disconnecting active swap can lose process memory.
Reopen devices after reconnecting the drive.

## FAT limits

* [VFAT](vfat.h) preserves mixed case and converts UTF-8 file and
  directory names to UTF-16 on disk. Each path component may occupy up
  to 255 UTF-8 bytes. Short aliases are unique within a directory.
  Case-insensitive matching covers ASCII. FAT16 has a fixed root
  directory size and long names consume multiple directory slots.
* The driver reports zero timestamps. It has no per-file Unix ownership
  or permission changes. Removing or replacing a busy directory returns
  `EBUSY`.
* The directory entry encoding limits a FAT volume to just under
  120 GiB. A fallback scan can take time on large volumes. FAT
  updates have no journal.

See the [ares volume tests](../ares/README.md#usb-partitions-and-filesystems)
for the checks run on emulated hardware.

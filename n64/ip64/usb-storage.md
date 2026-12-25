# USB storage on IP64

Select [`usbmode=host`](bootenv.md#usb-mode) in the ROM's SRAM settings.
Use the TV or UART console. The default `device` mode provides USB
Ethernet. The boot EFS stays in cartridge ROMFS in both modes. The
`rootrw` setting applies only to that boot image.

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
fails validation. It scans again on reconnect. Avoid changing the
partition table while the drive is in use.

Mounts and swap activation are manual. Confirm the layout independently
before writing. A partition number alone cannot identify its contents.
Keep raw writes away from mounted filesystems and active swap areas.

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
  120 GiB. Mounting scans the FAT for an exact free cluster count and
  can take time on large volumes. FAT updates have no journal.

See the [ares volume tests](../ares/README.md#usb-partitions-and-filesystems)
for the checks run on emulated hardware.

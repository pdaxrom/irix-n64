# IP64 filesystems and swap

The kernel mounts EFS on `/` from a file on N64cart or a USB partition.
The cartridge filesystem remains available at `/romfs` in both cases.

| Path | Use | Persistence |
| --- | --- | --- |
| `/` | IRIX programs, configuration and home directories | Read-only by default |
| `/var` | RAM-backed EFS for logs and temporary files | Cleared on reboot |
| `/tmp`, `/usr/tmp` | Links to `/var/tmp` on multiuser images | Cleared on reboot |
| `/romfs` | Cartridge files, accessible to root | Writes persist even with `rootrw=0` |

## Select a root

Set `root` in the ROM's [boot settings](bootenv.md#options). Use the
ROM and `/unix` from the same build.

| Source | Example | Preparation |
| --- | --- | --- |
| Standard cartridge | `romfs://irix.efs` (default) | [Install the kit](../README.md#install-on-n64cart) |
| SDK cartridge | `romfs://irix-sdk.efs` | [Set the SDK boot variables](../sdk/README.md#set-the-boot-variables) |
| USB partition | `/hw/disk/usb0p2` | [Install or copy an EFS and select the block device](usb-storage.md#booting-from-usb) |

To save individual files on the cartridge see [Using /romfs](romfs.md#using-romfs).
To add a FAT or EFS disk without changing the root,
[mount a data volume](usb-storage.md#mount-a-data-volume).

## Checking the root at boot

Back up the image before enabling writes. The kernel first mounts the
root read-only. On the 6.5 images [bcheckrc](../efs/bcheckrc) runs
`fsck -t efs -c` on `/hw/rdisk/root` with the selected policy.

* `rootrw=0` uses `-n` to report errors without modifying the disk.
* `rootrw=1` uses `-g` for gentle repair. On success the kernel rechecks
  the superblock and reports `EFS root mounted read-write after check`.
  A failed check or remount leaves the root read-only.

Images without `fsck_efs` rely on the kernel's clean-superblock check.
If the root cannot mount or needs offline repair, boot a separate image
and inspect the damaged volume while unmounted.
The [cartridge block driver](romdisk.c) can update an image in place
but cannot grow it.

On multiuser images, run `grep ' / ' /etc/mtab` to check the result.
Mounting `/proc` records the root mode after `bcheckrc` finishes. The entry
shows `rw` only if the remount succeeded, otherwise `ro`.

### Missing login prompt on a 6.2 SDK root

On a 6.2 SDK root, if a switch back to read-only loses the login prompt,
boot writable and check `ls -l /dev/console /dev/systty`. Only if both
links were replaced by character devices numbered 58, 0, restore them
as root before shutting down.

```sh
ln -sf ../hw/console /dev/console && ln -sf console /dev/systty && sync
```

## RAM disk and swap

Check `df -k /var` for space and `df -i /var` for free inodes on the
[RAM disk](vardisk.c). Save work on writable EFS or copy it to the
cartridge before shutdown. For large builds put `TMPDIR` on writable EFS.

`swap -l` shows logical swap. [Compressed swap](zram.h) uses RAM and
does not enlarge `/var`. See the [development image settings](../dev/README.md#space-and-memory)
for capacity and memory limits. To add a USB swap partition, follow
[Swap and removal](usb-storage.md#swap-and-removal).

Before switching off, [halt the system](romfs.md#shutdown-and-reset).
Keep a USB root and its hub powered until `IP64 halted`.

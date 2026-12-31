# Cartridge files and EFS

IP64 mounts a partition image such as `irix.efs` on `/` and exposes the
cartridge filesystem separately at `/romfs`. Use the [boot settings](bootenv.md)
to select the root. A cartridge root is a raw EFS image with a superblock at
byte 512, without an SGI volume header.

| Path | Use | Persistence |
| --- | --- | --- |
| `/` | IRIX programs, configuration and home directories | Read-only by default |
| `/var` | RAM-backed EFS for logs and temporary files | Cleared on reboot |
| `/tmp`, `/usr/tmp` | Links to `/var/tmp` on multiuser images | Cleared on reboot |
| `/romfs` | Cartridge files, accessible to root | Writes persist even with `rootrw=0` |

## Using /romfs

Use RAM for compiler scratch files. Each small NOR update can require
rewriting a 4 KiB sector. Run these commands as root to save an SDK source
under an unused name.

```sh
df -k /var /romfs
test ! -f /romfs/hello.c && cat /sdk/hello.c > /romfs/hello.c
cmp /sdk/hello.c /romfs/hello.c && sync
```

The [driver](romfsdrv.c) protects the active image against replacement,
rename, removal and writes through `/romfs`. Other images remain writable.
With a USB root, no cartridge image is protected. Close host ROMFS tools
before starting IRIX. ROMFS has no Unix permissions or timestamps. Keep
executables and private files on EFS.

`WEL cleared after resample` means the flash needed another status read
at the end of a write. The driver still verifies the sector. If it reports
`flash write disabled`, stop writing and check the affected file after
a clean restart. Never launch a partial ROM.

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
and inspect the damaged volume while unmounted. The [block driver](romdisk.c)
can update an image in place but cannot grow it.

On multiuser images, run `grep ' / ' /etc/mtab` to check the result.
Mounting `/proc` records the root mode after `bcheckrc` finishes. The entry
shows `rw` only if the remount succeeded, otherwise `ro`.

On a 6.2 SDK root, if a switch back to read-only loses the login prompt,
boot writable and check `ls -l /dev/console /dev/systty`. Only if both
links were replaced by character devices numbered 58, 0, restore them
as root before shutting down.

```sh
ln -sf ../hw/console /dev/console && ln -sf console /dev/systty && sync
```

## Shutdown and RESET

`halt` stops IRIX. Wait for `IP64 halted` before switching off.
`reboot` reloads the same ROM with the current SRAM settings.
`sync` alone leaves filesystems mounted. RESET can interrupt flash
writes and leave EFS dirty. Use `make ares-romfs` and `make ares-power`
for [emulated tests](../ares/README.md).

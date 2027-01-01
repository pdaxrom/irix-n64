# N64cart ROMFS on IP64

The cartridge filesystem mounts at `/romfs` and is accessible to root.
Writes here persist even when the [EFS root](storage.md) is read-only.
A cartridge root is a raw EFS image such as `irix.efs` with a superblock
at byte 512, without an SGI volume header. Use [boot settings](bootenv.md)
to select the image.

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

The kernel initially mounts the selected EFS read-only. Follow
[the EFS check and remount procedure](storage.md#checking-the-root-at-boot)
before enabling writes or repairing an image.

## Shutdown and RESET

`halt` stops IRIX. Wait for `IP64 halted` before switching off.
`reboot` reloads the same ROM with the current SRAM settings.
`sync` alone leaves filesystems mounted. RESET can interrupt flash
writes and leave EFS dirty. Use `make ares-romfs` and `make ares-power`
for [emulated tests](../ares/README.md).

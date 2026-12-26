# Cartridge storage on IP64

One kernel can boot multiple EFS images. Keep each as an ordinary MISC
file in N64cart ROMFS. The default works with an empty SRAM save.
The same ROM can [boot from a USB EFS partition](usb-storage.md#booting-from-usb)
with `usbmode=host`. In that case no ROMFS file is pinned as the root.

| SRAM setting | Effect |
| --- | --- |
| `root=romfs://irix.efs` | Boot the top-level `irix.efs` file (default) |
| `root=romfs://dev/sdk.efs` | Boot `sdk.efs` in the cartridge's `dev` directory |
| `rootrw=0` | Mount EFS read-only (default) |
| `rootrw=1` | Request repair and a writable remount after the boot check |
| `rootatime=1` | Restore automatic access-time writes to the selected writable EFS |

By default (`rootatime=0`), reading directories, loading programs and
reading files on the cartridge root leave their access times unchanged.
This avoids delayed sector erases from otherwise read-only activity.
Explicit timestamp changes, writes, modification times and status changes
retain normal EFS behavior. The setting also applies to a USB root.
Other USB mounts and `/var` retain their own settings.
Actual writes can still delay the console during flash programming.

These are [IP64ENV1 settings](bootenv.md). The manager can supply the
following payload for a development image. The compiler adds the final NUL.

```c
static const unsigned char payload[] = "root=romfs://dev/sdk.efs\0rootrw=0\0";
```

In the N64cart manager's per-ROM IP64 Boot Environment editor, select
**SRAM 1Mbit** as the save type for the ROM, use **Add Variable** with
key `root` and value `romfs://dev/sdk.efs`, then save in **Override (.env)**
mode. The manager stores the overrides under `/saves`. Its editor accepts
up to 127 characters per value.

The path is case-sensitive. The kernel accepts up to 53 bytes per component
and 255 bytes for the entire value. Empty components, `.` and `..` are invalid. The
[boot reader](romfs.c) checks the sector chain, EFS length and superblock
magic. A selected file that is missing or fails these checks stops boot.
Look for the selected path and the actual EFS mount mode on UART.
`kernname=/unix` still identifies the matching kernel inside EFS.

## Checking the root at boot

The kernel always mounts the selected EFS read-only first. A valid
superblock with an unclean state can reach init if the files needed
for startup are readable. An invalid checksum or geometry can prevent
the initial mount. Keep a separate bootable image for offline repairs.

The `fs::sysinit` entry runs [`/etc/bcheckrc`](../efs/bcheckrc) before
single-user or multiuser startup. On the IRIX 6.5 system and SDK images,
`/sbin/sgikopt rootrw` selects the policy for both USB and cartridge roots.

| Boot setting | Check on `/hw/rdisk/root` | Result |
| --- | --- | --- |
| Omitted or `rootrw=0` | `fsck -t efs -c -n` | Report problems without writing. Keep `/` read-only. |
| `rootrw=1` | `fsck -t efs -c -g` | Attempt safe repairs and request RW only on success. |

The IRIX EFS checker skips the scan on a clean filesystem (`-c`). For
a dirty filesystem, gentle mode (`-g`) stops if a repair risks data loss.
The dedicated raw root node lets the checker access the selected disk
while the filesystem is read-only. The mounted USB partition stays
protected against ordinary raw writes.

After a successful check with `rootrw=1`, the script runs `uadmin 4 0`
(`A_REMOUNT`). The kernel checks the boot permission, rereads the on-disk
superblock and requires a clean state and matching geometry. Only then
does it report `EFS root mounted read-write after check`. A failed check
or remount leaves the root read-only. Inspect the console log before
attempting an offline repair.

Update the kernel and root image together. Older images without the
sysinit entry stay read-only. Rebuilt minimal and legacy images without
`fsck_efs` rely on the kernel's clean-superblock check for remount.
They require offline repair after an unclean shutdown.

## Using /romfs

The [IRIX VFS driver](romfsdrv.c) mounts the cartridge on an existing
`/romfs` directory before PID 1 starts. Rebuild older images to include
this mount point. Without it, the selected EFS can still boot.
Only root has access because raw images can contain protected guest files.
The cartridge library hides the firmware, file list and allocation map.

On a [development image](../dev/README.md), these shell commands save a
source file and rename it.

```sh
mkdir /romfs/work
cat /sdk/hello.c > /romfs/work/hello.c
echo '/* saved on the cartridge */' >> /romfs/work/hello.c
cat /romfs/work/hello.c
mv /romfs/work/hello.c /romfs/work/main.c
```

Writes, truncate, append, directory creation, rename to an unused name and
removal use the N64cart implementation in `$(N64CART)/fw/romfs/romfs.c`.
New files use type MISC. ROMFS has no Unix ownership or timestamp fields.
Use EFS for executable files and Unix permissions. Keep compiler temporary
files in RAM under `/var`. Each small write to NOR can require erasing and
rewriting a 4 KiB sector.

The driver pins the selected directory entry and its chain for the entire
boot. Even root cannot remove, rename, truncate, replace or append to the
mounted image through `/romfs`, or rename a directory containing it.
The lock follows the selected file. **Other EFS files remain ordinary
cartridge files.** Do not use another ROMFS writer while IRIX is running.

### Staging a kernel over Ethernet

Use a trusted network. The stock [FTP service](console.md#ftp-file-transfers)
denies root logins. Transfer binary data as `user` to a private staging
directory in `/var/tmp`, then use a local root console to write the ROM.
Keep the existing bootable ROM and save settings intact. Use a fresh
basename and a temporary extension until verification succeeds. Use
`rootrw=0` during testing so a flash failure cannot prevent a clean
unmount of a writable system disk.

Check `df -k /var /romfs` first. A development root with a 1 MiB
`/var` can stage one 496 KiB piece at a time. On the workstation,
`split -b 507904 -a 1 kernel.z64 part.` produces pieces in order.
Compare the size and `cksum` of each uploaded piece with the source.
Move the piece to a root-only directory before copying it. Append
each verified piece in order with `dd if=part.a bs=65536 >>/romfs/new.tmp`,
substituting the appropriate input filename. Record the previous length
and never retry an append blindly. Run `sync` and compare the new range
against the staged piece before freeing RAM. For a full 496 KiB piece,
the first range starts at sector 0, the next at 124 and so on.

The IP64 driver groups catalog and allocation updates within each
`write(2)` under the ROMFS lock. The data path uses the existing 4 KiB
buffer. A 64 KiB write can thus grow a file by 16 sectors with one
catalog update. In ares, appending 496 KiB from RAM with a 64 KiB
`dd` block size gave identical 128 MiB flash images on V4 and V6.
The old kernel erased the catalog sector 124 times and the affected
map sector 123 times. V6 erased them 8 and 7 times respectively.

During a hardware test with that older driver, an erase completed but
the first catalog sector was left blank. Recovery required a verified
copy of the previous catalog and a comparison against the physical map.
Keep current copies of `flashlist` and `flashmap` on the workstation.

Compare the final byte count and `cksum` against the complete ROM,
prepare matching [boot settings](bootenv.md) under `/romfs/saves`,
then rename the file to an unused `.z64` name and run `sync`. Select
it from the manager after a clean halt and power cycle. A warm
`reboot` restarts the old cartridge mapping.

On hardware, V6 resumed the V5 ROM upload over RTL8150 after verifying
the first 150 sectors (600 KiB) against the original ROM. The remaining
346 sectors arrived in three FTP transfers of 480, 480 and 424 KiB.
Each appended range matched its staged input on readback. The complete
2,031,616-byte file matched the workstation's POSIX `cksum` (1519948359).
Both ROMs have separate save settings with `rootrw=0` and `usbmode=host`.
Use V6 or later for further uploads. V5 still updates metadata per sector.

Grouping metadata writes reduces erase cycles but does not make catalog
updates atomic. The driver retries a completed flash status read once if
the sample exceeds one byte. It never replays an erase or program command.

### Local storage throughput on V7

An IRIX program on the N64 wrote random bytes from memory in 64 KiB
blocks, closed the file, reopened it and compared every block. It timed
the write and read calls separately, excluding creation, close, comparison
and deletion. The [RTL8150 tests](console.md#rtl8150-throughput-on-v7)
used the same system with the SDK root mounted read-only.

| Destination | Test size | Write (KiB/s) | Read (KiB/s) |
| --- | ---: | ---: | ---: |
| RAM-backed EFS in `/var` | 6 × 256 KiB | 3256 | 6320 |
| N64cart ROMFS | 1 × 512 KiB | 18.0 | 73.2 |

Uploading 512 KiB to RAM at the default FTP rate takes about 3.2 s.
The local ROMFS file took 0.20 s to create, 28.49 s to write and
7.00 s to read back. These are separate stages. The ROMFS measurement
includes the cartridge driver and PI bus. It does not measure the
bare NOR chip or a USB disk.

The 64 KiB writes amortize catalog and map updates. For each 4 KiB
sector, [ip64_flash_replace](flash.c) still reads the old data, erases
if any bit must change from zero to one, programs the required 256-byte
pages and reads back each changed sector for verification. SSI reads
currently poll status and transfer one byte at a time over PI. A block
transfer in cartridge firmware could reduce those accesses while
retaining verification.

### Diagnosing SSI read errors

On the first V6 boot, PID 1 faulted at `0x0fa2b320`. The 14 KiB request
starting at EFS block `0x13e7` included a 256-byte chunk at file offset
`0x27e800`. The saved ROMFS map placed it at flash address `0x043a9800`.
The first command returned `0x221` at index 22. The six-byte fast-read
header makes this data byte 16. The offline copy contains `0x24` there,
so masking the register to eight bits would give the wrong byte.
The retry timed out at index 249 with `SSI_SR=1`. IRIX returned EIO
and delivered SIGBUS to init. On the following boot, 6,000 direct reads
of the chunk and 160 reads of the entire request through `/romfs` showed
no differences or errors. The source of the invalid PI sample is unknown.

V7 starts every byte with an empty RX FIFO. On an invalid sample,
unexpected pending byte or timeout, it records PI status, SSI status
and SYS_CTRL before restoring quad mode. It prints the snapshot after
releasing PI. In SPI mode, `sr=1` means TX has space and RX is empty.
Bit 1 indicates a pending RX byte. Bits 0 and 4 of `ctrl` should both
be clear while CS is asserted. The snapshot is a later observation
than the value on the error line.

Only a failed read with confirmed cleanup can restart. The driver
allows two retries at the original address and compares any recovered
chunk against a fresh read before returning success. A verification
error or persistent fault fails the request. The usual successful
read still takes one command. See the [ares tests](../ares/README.md#pid-1-read-failures).

On the N64 with a hub, a flash drive and the RTL8150, V7 completed
6,000 reads of the 256-byte chunk and 160 reads of the 14 KiB request
without an I/O error or a byte difference. All 240 concurrent pings
returned. A warm IPL3 reboot reached multiuser login without an SSI
error or recovery report. Before and after reboot, POSIX `cksum` matched
the saved EFS image for both ranges (3857608761 and 3429696492,
respectively). Only the simulator reproduced the paired faults on V7.

## Writable EFS

Use `rootrw=1` only on a backed-up test cartridge and a disposable copy
of the image. The [block driver](romdisk.c) can change bytes inside the
pinned file but cannot grow it. The ROMFS lock remains in force. The
kernel keeps EFS read-only if the cartridge does not support writes, the
file mode prohibits them or the catalog fails validation.

### Switch a used SDK root back to read-only

The following workaround applies to legacy IRIX 6.2 images.
On a writable SDK root, IRIX 6.2 `init` can replace the original
`/dev/console` and `/dev/systty` links with the `cn` device (58, 0).
On the next read-only boot, the shell's `>/dev/console` redirections
can fail during multiuser startup. In ares this left the UART without
a login prompt. Keeping `rootrw=1` across boots works without extra steps.

To switch back to `rootrw=0`, first boot with `rootrw=1`, save your work
and log in as root. Check `ls -l /dev/console /dev/systty`. If both are
the stock 58, 0 device, restore the original links before shutdown.

```sh
ln -sf ../hw/console /dev/console && ln -sf console /dev/systty && sync
ls -l /dev/console /dev/systty
```

Check for `console -> ../hw/console` and `systty -> console`. Run `halt`,
wait for `IP64 halted`, power cycle and select `rootrw=0` in the manager.
In ares the same 48 MiB image then booted to a multiuser login and ran
the [saved IRIX application](../dev/README.md#keep-the-program-across-boots).

## Shutdown and RESET

Finish your work and close files first. The commands below are available
on every bootable image.

| Command | Result |
| --- | --- |
| `sync` | Request filesystem writeback. A writable EFS remains mounted and active. |
| `halt` or `shutdown -y -g0 -i0` | Shut down through IRIX run level 0. Wait for `IP64 halted` on UART or TV before turning off the power switch. |
| `reboot` or `shutdown -y -g0 -i6` | Shut down through run level 6, then reload the same ROM through its IPL3. |

The N64 has a manual power switch. The kernel leaves the halt message on
the display. A busy cartridge prevents the warm jump.

Physical RESET asserts VR4300 IP4 (IRIX `CAUSE_IP5`). The kernel masks
the held line and stops the devices before the PIF resets the console.
If a NOR sector update is in progress it tries to program the remaining
pages before stopping. The pre-NMI window is too short for a full IRIX
shutdown. RESET can lose pending writes and leave EFS dirty. Use `halt`
or `reboot` for a clean unmount.

The [SPI driver](flash.c) verifies sectors by reading them back and disables
writes after a failed update. Neither EFS nor ROMFS provides power-loss
atomicity. An interrupted metadata write can damage multiple files,
including the mount information for a pinned image. Keep a separate backup.

On an 8 MiB N64 with N64cart firmware 1.13, the write test used a separate
EFS image selected via SRAM. Both EFS and ROMFS preserved the edited text
and the 9,076-byte copy of `/sbin/sync` across `sync`, `halt` and power-off.
USB readback confirmed both copies byte for byte, a clean EFS superblock
and a valid checksum. The driver rejected writes to the mounted image
through its ROMFS path. After cleanup, all 50 pre-existing entries and
27,483 sector links were unchanged. The multiuser image also passed a
software reboot through IPL3. The RESET test has only run in ares.

## Flash read diagnostics

SSI stands for Synchronous Serial Interface. N64cart exposes the RP2040
SSI controller's status and data registers on the PI bus for SPI access
to the flash chip. `IP64 I/O SSI data invalid` means the [flash driver](flash.c)
read a value outside the byte range from the data register. It restores
the bus state and retries the entire read command once, up to 256 bytes.

In the hardware log, `status=deadbeef` at `addr=05925100` was followed by
`IP64 I/O recovered` at the same address with `count=00000100`.
The retry completed all 256 bytes. These messages alone cannot identify
the cause of the first invalid register read.

## Build and tests

Both kernel builds link the same freestanding big-endian o32
[adapter](cartstore.c) compiled with libdragon's GCC. The IRIX interfaces
use the normal kernel toolchain. The ROMFS catalog is loaded on first use,
or before a writable EFS mount. At 128 MiB the map, directory, protection
bitmap and two sector buffers total 84 KiB. Writable EFS adds a 4 KiB
sector buffer. The early boot sector index uses 2 KiB. Each concurrent
ROMFS read allocates at most 4 KiB until it finishes. Readers hold a
shared IRIX lock on the catalog and map. Writers and metadata operations
take that lock exclusively. Each PI transaction still has one owner.

`make test-cart` exercises fragmented images, corrupt chains, overlapping
files, protected metadata and I/O failure handling on the host.
`make ares-romfs` runs the [five-boot test](../ares/README.md#romfs-test)
on disposable emulated flash.

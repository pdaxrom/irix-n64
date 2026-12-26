# Booting IRIX IP64 in ares

This headless test runs the N64 reset vector, PIF boot ROM, libdragon IPL3 and the supplied Z64 with an 8 MiB Expansion Pak configuration. The [Makefile](Makefile) pins [ares](https://github.com/ares-emulator/ares/tree/99a40a48677075c4b6b120ef69c656fe48fbed98) and selects the reference CPU and RSP interpreters. The VR4300 core executes normal TLB translations, I-cache and D-cache accesses, CP0 exceptions and PI transactions. The frontend supplies the extra RDRAM bits that the Vulkan backend normally allocates. There is no display.

## Running the test

Run from the repository root with a C++20 compiler, Git, the libdragon toolchain and the N64cart sources. Prepare the [local build prerequisites](../ido/README.md#inputs) and [EFS inputs](../efs/README.md). `make ares-test` builds the IDO kernel, ROM, matching ELF and minimal root on macOS. It uses `out/macos-efs/cart.bin` for simulated flash. No cartridge or SSH connection is needed.

Use `make native-ares-test` to boot the existing native `out/irix.z64`, `out/irix.elf` and `out/irix.efs`. The network and I/O tests require the default `CART_POLL=0` and `CART_USB=1` settings.

```sh
make ares-fetch
make -j5 ares
make ares-test
make ares-test PI_CYCLES=188
```

Skip the fetch with an existing checkout at the pinned revision. Set `ARES` to its directory if different from `out/ares`. The build applies [headless.patch](headless.patch) to private copies and leaves the checkout unchanged. Tested on Apple silicon with Apple Clang 21.

* `ARES_IMAGE=irix-p16` selects an existing Z64 and ELF pair in `out/` and skips kernel compilation. [trace.awk](trace.awk) extracts instruction addresses from that ELF. `EFS=/path/to/image.efs` supplies an existing minimal image. The root listing and loader checks depend on the tested IRIX userspace.
* `ARES_MODES="P I U"` boots three times. P advertises a polling UART, I adds RX interrupts and U adds the N64cart USB controller on the shared CART line. The normal kernel receives no input before the first shell prompt. Archived P0 builds with a selector also accept R, C and T.
* `make ares-test CART_POLL=1` selects P and M for the polling-only kernel. M advertises the same hardware as U. The test requires polling, no RX IRQ enable and no USB enumeration while running the same shell commands.
* `make ares-test CART_USB=0` exercises the IRQ-only kernel against P, I and U. U continues to advertise both USB and IRQ. The test requires UART interrupts, `USB=off`, zero writes to the USB registers or DPRAM and zero enumeration events.
* The frontend checks PI pulse width `0x12` on the normal build. Archived P0-11 images also compare the two uncached checksums with the ELF `.text`. The test checks VI scanout, the RI automatic refresh bit and the framebuffer border. The PNG beside each successful log comes directly from the guest's logical framebuffer area. The reference core does not simulate DRAM charge loss when VI is off.
* `PI_CYCLES=250` uses upstream PI read timing. The override changes the cost of reads in the cartridge register window only. At 188 cycles the P0-7 TTY checkpoint matches the physical log at tick 0xfc. This is an empirical setting. Other checkpoints differ.
* Inspect `out/ip64-ares/<image>-<mode>-<cycles>.log` for UART output and `.trace` for CPU and cache state. [check.awk](check.awk) requires the first plain `ls` to list the root, followed by the utility tests. The normal build also lists `/`, `/dev` and `/bin` and checks integer division. A recovered segmentation fault still fails the run.

## N64cart model

[main.cpp](main.cpp) attaches a PI device at 0x1fd01000 using paired big-endian halfwords. It implements the signature, capabilities, UART, CS and quad mode controls, SSI status and data, JEDEC ID and firmware size. The MX66L1G45G reports C2 20 1B. The firmware size of 42,444 bytes places ROMFS at 0x10000. The existing [host fixture](../tests/root.c) uses the cartridge firmware's ROMFS writer to pack the same EFS into a fragmented 128 MiB test image. The kernel runs its SPI driver for every byte. The game ROM uses the normal ares ROM device.

The UART model schedules characters at 115200 8N1, with a 32-byte RX FIFO, a 4 KiB TX ring, a TX FIFO and the shared cartridge interrupt. It feeds commands after seeing prompts. The firmware menu, RP2040 execution, precise FIFO interrupt thresholds, SSI delays, a physical USB link, save devices and analog behavior are outside this boot test. The console's sector layout and warm restart state can differ. The upstream PI warning on the first UART status read reflects the posted write and bus latch. The guest still has to pass all output checks.

### ROMFS test

Run `make ares-romfs` with both the minimal root inputs and the
[IRIX 6.2 development media](../dev/README.md#inputs). The test creates a
private 128 MiB cartridge with a fragmented `irix.efs` and a second EFS at
`dev/sdk.efs`. It selects the second image through the SRAM boot record.
The emulator implements write enable, busy status, sector erase and page
programming. The ROMFS and power tests can update the private NOR copy. Each output flash file
is created separately and the test removes temporary files on exit.

1. Write files under `/romfs` and check that the selected image and its
   parent resist destructive operations. Compare both EFS files with the
   inputs byte for byte.
2. Boot the saved flash in a fresh process. Read the files and require
   zero erases and page programs.
3. Request `rootrw=1`, write through EFS, test the raw image lock again
   and run `halt` through the IRIX shutdown scripts. Extract the selected file and check
   the clean superblock and saved data using `efscat`. Compare the other
   EFS with its original.
4. Reboot read-only, check the saved data and require write rejection and
   zero NOR updates.
5. Repeat step 3 from the same starting image with `rootatime=1`.
   Compare the on-disk access time of the test script with `efscat --atime`.
   It must change only in this last run.

The five UART logs and SPI counters are in `out/dev/romfs-test/`.
This test models the NOR protocol. Erase times, power failure and wear on
real flash are outside its scope.

### Power tests

`make -j4 ares-power` runs four cases with the normal ROM and 8 MiB of
RDRAM. UART logs and traces go to `out/ip64-ares/*-power-*`.

* Write a file on a disposable writable EFS and run `sync && reboot`.
  Check the jump to SP DMEM, the IPL2 register values, the PI mapping
  and the USB shutdown. Require two kernel boots and two shells in one
  emulator process. Read the file back, run `halt`, then check the clean
  superblock and file contents independently with `efscat`.
* Log in on UART with the multiuser test account and run
  `shutdown -y -g0 -i0`. Builds without USB use the single-user shell.
* Assert the VR4300 pre-NMI line from an idle shell.
* Assert the same line during a NOR erase on a writable EFS. Check that
  all 16 pages in the test sector are programmed in order and no further
  sector is erased.

Both RESET cases require VI and USB to stop within the 200 ms budget
used by libdragon. The test ends at the wait for hardware reset. It
does not emulate the subsequent physical NMI, RP2040 execution or real
flash programming delays.

### UART latency test

`make -j3 ares-uart` boots three 8 MiB machines with a read-only root,
USB host mode and zero, one or two background reads of `/romfs/irix.efs`.
The test disables echo and compares 128 lines returned by `cat` at
115200 baud. The traces in `out/ip64-ares/*-uart-*.trace` separate
arrival of CR to FIFO drain from drain to the first reply byte. The
first line includes process startup. `max_warm_us` covers the remaining
127 lines. All times use emulated CPU cycles. This test isolates read
contention. See [hardware measurements](../ip64/console.md#uart-input-during-cartridge-reads)
for the additional effect of writes on a physical cartridge.

### USB HID test

Run `make test-hid` for the [decoder tests](../tests/hid.c) alone.
`make ares-hid` runs them and boots the multiuser IRIX 6.5 test image.
The [receiver](hid.hpp) first exposes separate non-boot keyboard, mouse
and gamepad interfaces, an unrelated vendor collection and a boot mouse
and keyboard with invalid descriptors. This exercises six periodic IN slots
including the hub. IRIX checks inventory, raw state, delta consumption
and keyboard permissions over UART.

The model checks the interface number, Report ID, length and payload
of every keyboard LED `SET_REPORT`. Repeating the Caps Lock report
must toggle the LED just once and produce an uppercase U on the TV.
The boot keyboard on interface 5 stalls a Num Lock write. Its next
press must still reach IRIX and trigger another LED request.

After removal, the model checks that only the hub retained a slot. It
inserts a low-speed keyboard with an absolute touchpad on the same port.
Both applications share an endpoint and interleave numbered reports
without Boot Protocol. The test checks low-speed preambles, endpoint
intervals and DATA toggles. It decodes the TV framebuffer and checks
that unplugging a keyboard while holding X stops the repeat. A held Z
on Joybus must repeat before the replacement keyboard types `hid`.
Lock keys arrive on ID 3. The resulting Output reports must use ID 9
with Caps Lock, Scroll Lock and Num Lock at bits 6, 7 and 8.
The tests use synthetic descriptors and leave physical devices untouched.

The direct low-speed case runs without a hub or Joybus keyboard. It
checks keep-alive framing and a keyboard and mouse sharing a single
unnumbered eight-byte report. After `Hi`, the keyboard sends Shift+A,
stays silent for 640 ms and releases Shift 160 ms before releasing A.
The TV must show uppercase and lowercase repeats. The raw keyboard and
mouse counters must count only the seven actual reports.

### USB host test

Run `make -j4 ares-usbhost` on macOS with the minimal and multiuser EFS
inputs. The kernel reads the selected role from the manager-format SRAM
record. A [simulated peripheral](stick.hpp) checks USBCTRL and DPRAM
operations through PI. The test never opens a physical USB device.
The model waits for the host to enable start-of-frame packets before
reporting a full-speed attachment. On N64cart v3 with firmware 1.13,
a directly connected flash drive reported zero speed with only the
pull-downs enabled. Starting SOF and low-speed keep-alive generation
before polling made the drive visible through reset and enumeration.

The flash drive uses an 8-byte EP0 to force multiple packets. The replug
case disconnects during the first descriptor request, returns with a
64-byte EP0 and boots the multiuser image through UART login. The model
checks debounce, reset recovery, SET_ADDRESS timing, DATA0/DATA1, status
directions, and both buffer status halves from
[RP2040-E4](https://pip-assets.raspberrypi.com/categories/814-rp2040/documents/RP-008371-DS-2-rp2040-datasheet.pdf#page=606).
Additional boots cover an empty port, STALL, timeout, an oversized
configuration, a vendor-specific interface and explicit `device` and
`off` settings. Use `make ares-net` to check default CDC ECM operation.

The `rtl8150` and `ecm` cases put an [Ethernet adapter](usbnet.hpp) on
the hub. The model checks vendor register writes or CDC interface
selection and packet filtering, bulk toggles, empty IN polls and the
end of frames that fill the last USB packet. Multiuser IRIX gets an
address over DHCP from the isolated peer. The guest tests a 128-byte
Ethernet frame and a full MTU, checks inventory across removal and
reattachment, brings the interface up and pings again.

The `rtlfault` case uses the same guest and hub. The model stalls the
first OUT of a ping, reports a missing handshake at byte 64 and holds
the next full-size frame at byte 128 with persistent NAKs. It checks
the retry PID, the RTL8150 register sequence and CLEAR_FEATURE for both
bulk endpoints. It also holds the 42-byte final OUT packet in the
controller without a handshake, then completes an IN retry after STOP.
All three pings must succeed, with no extra hub or port reset.
These injected faults exercise the driver's recovery paths
independently of the failure rate on a physical adapter.

Four more RTL8150 cases cover Bulk IN. Each reads the guest's
`netstat -inq` counters and verifies all three ping replies.

* `rtlrx` holds EPX without a handshake at offsets 896 and 1408,
  then completes the final IN in the upper half of the buffer control
  register during STOP. The model checks the PID on each retry.
* `rtlseq` presents a completed 64-byte packet with DATA_SEQ_ERROR
  and TRANS_COMPLETE both set, as seen on the physical adapter.
  It then supplies a duplicate with the previous PID and completes
  the correct retry in BUF1 during STOP. The next token must use the
  expected PID and the ping must arrive exactly once. For an empty
  network IN, the model compares the full-speed NAK retry interval
  with the time to STOP plus a simulated 60 us of PI latency. This
  checks the timing margin, not the actual PI latency on hardware.
  Check that subsequent packets and OUT retain the initial retry
  interval and that the low-speed field is unchanged.
* `rtlpace` delays twelve consecutive packets by 10 ms each, with NAK
  while data is pending. The complete frame exceeds the former 100 ms
  deadline. Each transaction makes progress within that limit.
* `rtldrop` inserts a separate 70-byte transfer, then refuses all three
  attempts at its second packet. IRIX must count one input error,
  discard the six-byte tail and receive the next frame intact.

Five tests put the drive on port 3 of a four-port full-speed hub.
The model checks the hub descriptor request, port power, status and
change acknowledgements, reset, address allocation and SET_CONFIGURATION.

* `hub` boots with the drive present.
* `hubplug` starts empty and delivers three interrupt IN reports for
  insertion, removal and reinsertion. It checks the interval, DATA toggle
  and rearming of the periodic endpoint. Both this case and `replug`
  require a multiuser UART login without Proclaim when the configured
  network interface is absent.
* `hubcycle` disconnects the entire hub with its periodic transfer pending,
  checks that the hardware slot is released and reconnects both devices.
* `hubrw` boots a dedicated test EFS. The [IRIX test](../tests/umass.c)
  verifies the initial contents and raw alignment and capacity checks.
  It writes three sectors at LBA 273 through `/hw/rdisk/usb0` and eight
  sectors at LBA 1024 through `/hw/disk/usb0` with `O_SYNC`. Opening
  the overlapping raw writer and block device together must give `EBUSY`
  in either order. After a hub unplug and replug, a raw reader kept
  open across the disconnect must fail
  with `ENXIO`. Fresh descriptors read both patterns back through the
  opposite interfaces. A further 129 KiB raw read ends at the last
  sector. The model checks the split into 256 and 2 sectors, and the
  guest checks every byte and the following EOF.
* `hubfail` rejects the first WRITE(10) with a failed command status
  wrapper. The guest checks for `EIO` and unchanged data before retrying.

Run the last two cases with `make -j4 ares-umass`. The test program is
installed only in `out/macos-efs/usb-test.efs`. The [SCSI target](umass.hpp)
uses a separate 4 MiB memory image with a volatile write-back cache.
Only SYNCHRONIZE CACHE(10) commits data. Reattaching discards the cache.
The model validates the Bulk-Only command wrappers, endpoint toggles,
sector ranges, both flushes and every byte of the disk after the test.
Bulk completions have a synthetic delay, including a longer wait for
cache synchronization in `hubfail`.

Inspect `out/ip64-ares/<image>-usbh-*.log` and the matching `.trace`.
These are synthetic descriptor values from the flash case.

```text
umass0: ARES USB FLASH 1.00, SCSI/Bulk-Only LUN 0, cache=write-back
umass: /hw/disk/usb0 /hw/rdisk/usb0 sectors=8192 bytes=512
usb0: addr 1 vid=1234 pid=abcd USB=200 EP0=8 configs=1
usb0: config 1 bytes=32 interfaces=1
usb0: interface 0 class=8/6/50
usb0: endpoint 83 type=2 maxpacket=64
usb0: endpoint 2 type=2 maxpacket=64
usb0: mass storage SCSI bulk-only IN=83 OUT=2
```

With the hub, look for these additional lines.

```text
uhub0: 4 ports, full-speed hub addr=1, powered
uhub0: port3 device attached speed=full addr=2 vendor=1234 product=abcd
```

The model checks the programmed transactions. Physical bus reset timing,
signalling, power and cable compatibility need a
[hardware test](../ip64/bootenv.md#usb-mode).

### USB root test

Run `make -j6 ares-usbroot` with the [IRIX 6.5 SDK inputs](../dev/README.md#inputs).
The test uses the 8 MiB machine, temporary accounts and a file-backed
USB drive. It never opens a physical disk. Allow several minutes for
the guest to transfer the system through the emulated hub.

1. Boot the cartridge SDK read-only. Create EFS in a 512 MiB GPT
   partition in slot 2. Set inode allocation hints in the free bitmap
   as seen on a previously used USB drive. Run [efscopy](../ip64/usb-storage.md#booting-from-usb)
   first with `-n`, then with `-v`. Reject a second copy onto the populated
   partition. Run `fsck -n` and halt. The model rejects writes outside
   the partition, during the dry run and after the copy completes. It
   also checks that the copy cleared the old inode hints.
2. Compare allocated inode numbers, metadata and contents against the
   original image on the host. Set `EFS_DIRTY` and an incorrect free
   block count with a valid checksum on the USB copy.
3. Set `root=/hw/disk/usb0p2`, `rootdelay=1` and `rootwait=2`. Withhold
   the drive and require a halt even with a bootable EFS in ROMFS.
4. Empty ROMFS for all remaining boots. Boot the drive directly with
   `rootdelay=2 rootwait=0` and no `rootrw`. Require the checker to report
   the wrong count and the drive to see zero writes.
5. Boot with `rootrw=1` through the hub and fail the repair write.
   Require a failed check, a working login and a read-only root.
6. Boot with `rootrw=1` and a working drive. Check the initial RO mount,
   automatic repair and RW remount. Build and execute `hello` with IDO
   at `-O2`, write `/usb-proof` and halt. Check the file on the host.
7. Reboot with explicit `rootrw=0` and an empty `rootwait` value. Connect the hub
   after 17 emulated seconds, require a clean EFS and read back the file.
   Force a separate `fsck -n` scan to verify the corrected free block count.

The UART logs and SCSI counts are in `out/ip64-ares/irix-dev65-root-*`
and `out/ip64-ares/irix-dev65-empty.*`. The temporary disk is removed
when the test exits.

### USB partitions and filesystems

```sh
make -j4 ares-volumes
make -j4 IRIX65=1 ares-sdk-volumes
```

The first target also runs as part of `ares-usbhost`. The [volume
rules](volumes.mk) build the ReBSD host tools and create a 47 MiB
[test disk](volumes.h) on hub port 3. The disk holds FAT32, EFS,
dedicated swap and FAT16 partitions. Three boots test the MBR, a GPT
converted from that MBR and the backup GPT with a damaged primary header.
Four additional boots vary the primary and backup FAT32 FSInfo sectors
and the active FAT's clean bit. The fixture counts sectors read at mount,
checks the reported free space after a replug and verifies that the
primary count is invalidated before allocation. It exercises occupied
and unknown hints, invalid counts, conflicting copies, a bad signature,
an out-of-range hint and a dirty filesystem.
All writes go to disposable emulated media.

The [guest program](../tests/volumes.c) checks raw partition bounds and
mounts all three filesystems together. It creates files, appends data
across cluster boundaries and checks VFAT directory entries, distinct
8.3 aliases, rename and deletion. Names include Cyrillic, a UTF-16
surrogate pair and a 255-byte component. A child with UID 100 moves
files and nested directories on each FAT volume, changes case and
replaces an open file while retaining access to its old contents.
The tests check parent links, directory cycle rejection, cross-volume
errors and the effect of a group write mask on two different callers.
After unmounting, the guest
adds and removes the 4 MiB swap partition with `swapctl`. The MBR case
also touches 1280 pages, checks their contents in reverse order and
requires SCSI reads and writes in the swap partition.

The hub then disconnects and reattaches the drive. The guest opens
fresh devices, mounts read-only and verifies the names and file data.
The host checks both exported FAT volumes with `fsck.fat -n` and reads
`/irix.txt` from the EFS partition with `efscat`. See
`out/ip64-ares/<image>-usbh-{mbr,gpt,gptbackup}.{log,trace}` and
`out/ip64-ares/volumes/`.

The second target logs into the multiuser SDK image over UART. As
`user` it runs `lsusb`, `lsusb -t` and `hinv -t usb` and checks that
the drive is on port 3 of the hub. The hub keeps the port empty until
both inventory commands show the removal. After reinsertion the test
checks the current drive address with `hinv -t usb -u 2`. It uses
the [default and private mounts](../ip64/usb-storage.md#fat-permissions-and-rename)
on GPT. As `user` it runs `mkdir`, `mv`, `cp` to FAT32 and `cp -r` from
FAT32 to FAT16. It rejects mode warnings even when `cp` exits successfully
and compares both copies after reconnect. On EFS it checks the creation
mask, overwriting an existing file, `cp -p` and restoration of a read-only
directory's mode. It adds USB swap after copying, lists it alongside zram
and removes it before disconnecting. See
`out/ip64-ares/irix-dev65-usbh-shell.log` with `IRIX65=1`.

With `IRIX65=1` a second SDK session runs the [disk utilities](../ip64/usb-storage.md#disk-utilities).
It edits the MBR, previews and performs GPT migration, tests protective
MBR handling and creates a fresh GPT. It deletes and recreates a
partition, then formats and mounts all three filesystems.
It checks exclusion of active mounts and swap, corrupts a disposable
FSInfo sector and tests detection, repair and read-only verification
after reconnect. The guest GPT and individual filesystems are available
under `out/ip64-ares/volumes/irix-dev65-admin/`. See
`out/ip64-ares/irix-dev65-usbh-admin.log` for the guest commands.
Set `IP64_LARGE_GPT=1` in the environment to insert a 12 GiB gap
before the backup GPT and exercise o32 `lseek64` beyond 4 GiB. This
mode exports only the individual filesystems to limit disk usage.

The legacy 6.2 test uses a prebuilt `cp` and copies the file into a
directory created with `mkdir`. Its prebuilt `swap` expects SGI disks in
`/dev/rdsk`. Only this test uses `-i` to skip the overlap check on the
emulator's dedicated swap partition. The 6.5 test runs the normal check.

### USB control transfers

Mode U uses a [scripted USB host](usb.hpp) and models the cartridge control latch, the RP2040 register aliases, the byte swap option, DPRAM and a shared interrupt with the UART. The host resets the bus, reads the device descriptor, assigns address 5 and fetches the configuration header, the 79-byte configuration in two packets and the UTF-16 MAC string. It selects configuration 1, sets the directed and broadcast packet filter and reads the link and speed notifications on EP3. The test checks 24 events, including the delayed address change, endpoint controls and completion interrupts. The timing is synthetic. No traffic leaves the emulator.

### Multiuser console test

```sh
make -j6 ares-initstate ares-sdk-initstate
make -j6 ares-commands ares-sdk-commands
make ares-sdk-commands COMPILER=mipspro73
make -j6 ares-ftp ares-sdk-ftp COMPILER=mipspro73 SDK_ROOTFS_KB=49152
make -j6 ares-sdk-multi ARES_VIDEO=320x240 ARES_DEPTH=16
make -j6 ares-multi
make ares-multi ARES_VIDEO=640x480 ARES_DEPTH=32
make ares-multi ARES_VIDEO=320x240 ARES_DEPTH=16 ARES_NTP=dhcp
make ares-multi ARES_VIDEO=320x240 ARES_DEPTH=16 ARES_NTP=retry ARES_TELNET=root
make ares-multi ARES_VIDEO=320x240 ARES_DEPTH=16 ARES_NTP=offline
```

The full test boots the same ROM in four combinations of `320x240` or
`640x480` and 16 or 32 bits per pixel. The [frontend](multi.hpp) supplies
`kernname=/unix`, `videotiming` and `videodepth` in the
[SRAM record](../ip64/bootenv.md). It checks VI pitch, depth, scaling,
border pixels and both origins during interlaced output.

The `commands` targets run the same checks against the standard and SDK
test images. The guest logs in on UART as `user`, changes its own password
and exercises the [console utilities](../ip64/console.md#console-commands).
After a clean halt the emulator saves its temporary NOR contents, boots
that copy read-only and verifies the new login, services and EFS write
protection. The tests use separate accounts and discard the NOR copy.
UART logs and traces are next to each `test.efs` or `multi-test.efs` as
`commands-{rw,ro}.{log,trace}`.

The `ftp` targets use the IRIX client and the server launched by `inetd`
on guest loopback. No FTP traffic leaves the emulator. The test logs in
as `user`, uploads a binary to `/var/tmp` on read-only boots and to
`/usr/people/user` on writable boots, lists it, retrieves it, checks it
with `cmp` and removes it. Data transfers use active FTP. The client
also requests a passive listener and checks for a 227 reply. The UART
session checks both home directories, `uptime`, `w`, `who` and the
inode counts while creating and removing 48 files in `/var/tmp`.
It reads TCP counters as a regular user and checks the interface,
FTP listener and routing tables with `netstat` as root. The test
requires zero flash writes on a read-only boot and a clean halt after
the writable run. See `ftp-{ro,rw}.{log,trace}` beside each test EFS.

The two `initstate` targets each pack one EFS and boot it three times.
The first run omits the key. The next two supply `initstate=s` and
`initstate=2` in the SRAM record. Each test authenticates on UART, runs
`ps -ef` and checks whether the expected processes started. It checks
the mount flags and `df -k` totals for the root, RAM disk and cartridge,
measures `/sbin` with `du`, verifies the VR4300 and installed memory with
`hinv` and reads a batch snapshot of memory and processes with `top`.
The inventory check matches N64cart, the enabled UART and USB modes,
the RCP revision, video, framebuffer and bus controllers. The default
boot also swaps the Joybus devices between ports, then disconnects all
three. The test checks the exact port list at each stage and the exit
status of `hinv -t joybus` with no devices attached.
`ares-sdk-multi` runs the console tests on the [SDK image](../dev/README.md).
The CPU check also catches unmasked interrupts during cartridge SPI
transactions, including TLB faults while writing the destination buffer.

The [multiuser EFS](../ip64/console.md) test has its own generated accounts.
It checks that [sysetup](../ip64/console.md#host-name) sets the host name
before getty starts. It requires `IRIS login:` on TV and
`IRIS console login:` on UART, including after logout. Both `hostname`
and `hostname -s` must print `IRIS`. The UART session checks that one
`syslogd` runs under PID 1 and reads `/var/adm/SYSLOG` to verify the
daemon startup record, kernel banner, both logins and a message sent by
SGI `logger`.

The isolated ECM peer advances the initial clock from 2000 to 2025.
For a writable EFS that saved the synchronized time at shutdown, it
echoes the guest time to avoid a second 25-year jump on the next boot.
With `ARES_NTP=dns` (default) it resolves
`pool.ntp.org` locally. With `ARES_NTP=dhcp` it supplies DHCP option 42
and expects no DNS query for the pool. Both tests require three requests, a single
step in SYSLOG and `date +%Y` reporting 2025. With `ARES_NTP=retry` the
first server sets the unsynchronized leap indicator. The test requires
three further samples from `1.pool.ntp.org` at a second address and
one clock step from that address. `ARES_NTP=offline` drops
the time replies and checks for a logged failure and the original year.
All modes require DHCP renewal and successful logins. No test sends
packets to the public pool. The multiuser fixture sets T1 to 24 seconds
and T2 to 30 seconds to accommodate cold EFS reads during DHCP setup
and time synchronization.

The [Telnet client](telnet.hpp) connects from the isolated peer to TCP
port 23 while the local sessions are active. The guest handles the TCP
handshake and the client negotiates echo. The 16-bit runs use
`ARES_TELNET=user` and an NXDOMAIN reverse lookup. The 32-bit runs use
`ARES_TELNET=root` and a numeric PTR like Mac Internet Sharing. Either
account can be selected explicitly. Both tests check that `inetd` runs
under PID 1, `login` rejects a wrong password, the shell receives the
login environment and client address, and `hostname -s`, `uname -a`
and `ps -f` run on `ttyq0`. Root also runs `ping` by name. The UART
signal tests wait for Telnet logout so `killall` cannot interrupt this
ping. Before logout the shell sends eight numbered lines with 1 KiB of
data each. The peer checks all 8,208 bytes after CRLF normalization,
including line order, and logs the segment count and elapsed guest time.
This exchange uses no host socket or cartridge credentials.

A user logs in on TV through an emulated Randnet keyboard on port four.
The test reads the rendered glyphs in RDRAM, checks the window size and
edits a command with Backspace. A simultaneous UART root session queries
the gamepad, mouse, empty port and keyboard, changes the LEDs, checks both
terminal owners, logs out and tries an incorrect password. On each line
the test waits for a foreground `cat` to copy input, sends Ctrl+C and
checks that the shell returns. The keyboard sends the two Randnet key
codes in a single report. The UART test also checks exit status 130 and
changes the interrupt character to DEL before logout. Both lines must
report `intr = ^C` again on the next login. The test also checks that
the unprivileged session cannot open the raw keyboard.

The TV user runs `ps` and the test reads the `tport` row from scanout.
On UART, `ps -ef` must show PID 1 and both login shells, and plain `ps`
must show `ttyd1`. The test starts two successive background pings to the
emulated gateway. It invokes SGI's external `/sbin/kill` by PID and
`killall` by name, then matches both termination reports to the child PIDs.

## USB network test

With the [network inputs](../efs/README.md#prepare-the-input-files-once) available, run `make ares-net`. It builds the USB-enabled IDO kernel and a separate network image at `out/macos-efs/net.efs`. The emulator uses `out/macos-efs/cart-net.bin` for this test. Run `make net-rootfs` to build only the filesystem.

For the native IRIX build, use a current ROM and ELF in `out/`.

```sh
make native-rom native-net-rootfs INDY=user@indy
make native-ares-net
make native-ares-net PI_CYCLES=188
```

The first command applies [a small prototype patch](../tests/net-root.patch) to a private copy and runs the Indy's `mkfs_efs` on a fresh regular file. The [network root](../efs/README.md#usb-networking) adds `ifconfig`, `ping`, `route`, Proclaim and configuration files. Keep `out/net-rootfs.tgz` and `out/net.efs` private. The next commands work offline with the cached image. They use a separate simulated cartridge, `out/ip64-ares/cart-net.bin`. The original root image, the standard emulator fixture and the physical cartridge stay unchanged.

Proclaim starts from `sysinit` and negotiates a 3600-second lease before
the first prompt. The isolated peer validates the transaction ID, address,
server selection and requested parameters. It sets T1 to 16 seconds and
T2 to 22 seconds so the daemon can enter its alarm wait after sysinit.
On the next ACK it changes DNS from 192.168.2.1 to 203.0.113.53.
The test lists both `/var` and `/var/adm` and rejects duplicate directory
entries. It checks the Proclaim cache, the resolver file and the actual DNS
query destination. The guest checks the default gateway with
`route -n get 198.51.100.7`, resolves `ip64.test.` and pings that address
through the gateway. No traffic leaves the emulator.

* `make ares-net ARES_REBIND=1` drops the unicast renewal and requires a broadcast DHCPREQUEST.
* `make ares-net ARES_DHCP=0` builds a static image and runs manual address and route commands.
* `ARES_ROUTE=0` selects the old ifconfig and ping test. Explicit `EFS=` overrides use this test unless you pass `ARES_ROUTE=1`. Use a matching ROM and image.

Mode U pairs a UART input byte with an unsolicited ARP broadcast in the DHCP test, or with the packet filter request in the static test. The CPU sees both causes on CART/IP3 at once. The guest sends three pings from `192.0.2.2/24` to `192.0.2.1`. The [isolated peer](ecm.hpp) receives EP2 bulk IN data, checks the Ethernet addresses and IPv4 and ICMP checksums, and sends ARP and echo replies on EP1 bulk OUT. The guest handles every transfer through its own USB, Ethernet and IPv4 drivers.

| ICMP payload | Ethernet frame without FCS | What the transfer exercises |
|---|---|---|
| 56 bytes | 98 bytes | A full USB packet followed by a short packet |
| 86 bytes | 128 bytes | Two full packets followed by a zero-length packet in each direction |
| 1472 bytes | 1514 bytes | A full 1500-byte IPv4 datagram split across 24 packets |

After the first local ping, the peer sends twelve numbered 60-byte echo
requests over bulk OUT before servicing bulk IN. It schedules them
100 microseconds apart to fill the eight-frame RX queue before the
callout runs. If EP1 has no available buffer, the host retries the same
transaction without advancing its offset. The test requires a retry and
checks all twelve replies for order, payload and checksums. The SDK
kernel at `e9fe399` returned only replies 1 through 7 at 250 PI cycles. Check
`out/ip64-ares/irix-ido62-U-250-net.trace` for the complete exchange.

The test also completes a bulk OUT transaction between the two
`USB_CTRL` writes used to copy an IN packet into DPRAM. It requires
the driver to service that OUT completion within one 100 Hz tick.
The trace records elapsed VR4300 cycles as `ECM OUT during TX`.
The queue alone cannot restore the firmware interrupt latch in this
case. The first queued SDK ROM exceeded the deadline. The same SDK
kernel with the extra read serviced it in 16,648 cycles at 250 PI cycles.

During the second ICMP exchange the emulator replaces one `USB_INTS`
read of `0x10` with `0x00980000`, a [sample from physical N64cart](../ip64/console.md#usb-interrupt-status-and-ierrs).
The next USB access must read `USB_CTRL` to rearm the interrupt while
the completion is still pending. An immediate second read of `USB_INTS`
fails the test. The host test in `make test-cart` also verifies one read
per poll, one input error per invalid sample and recovery on a later IRQ.

```text
ECM USB_INTS 00980000 rejected, IRQ rearmed
ECM shared=1 ARP=1 echo=3 ZLP in=1 out=1
ECM burst replies=12/12 OUT retries=18
```

The test covers the guest protocol stack through the emulated endpoint buffers. Real host driver binding, USB electrical timing and sustained throughput require hardware tests.

### PID 1 read failures

Run `make ares-io` to build the local USB-enabled ROM and minimal EFS
and run all seven cases. Use `make native-ares-io` for the IRIX build.
The cartridge supplies the faults. The tests leave guest memory and
CPU registers alone.

The replay case uses the EFS block numbers and low 12 bits of the failing physical addresses from the P18 hardware log. The flash sector chain on the console is unknown. The fixture uses the first matching 256-byte chunk in each request. Its single gap after the first sector places all three chunks at `0x23000 + 512 * block + offset`. Other cases watch the instruction TLB miss at `0x43956c` in the Indy's static init.

| Case | Expected outcome |
|---|---|
| `replay` | Return `0x4`, `0x100c0000` and `0x4` at EFS blocks `0x125e`, `0x1009` and `0x178`. Require one recovery report, a working init and the full shell workload. |
| `ctrl` | Return `0x4`, `0x100c0000` and `0x411`. The last value would change SRAM size. Accept the fourth sample, preserve the original `0x11` and run the shell workload. |
| `stuck` | Reject four bad control samples. Check the EIO and PID 1 SIGBUS without another attempt. |
| `overlap` | A USB broadcast arrives during SPI with the cartridge USB interrupt gated. Require deferred interrupt delivery and endpoint completion after quad mode returns. While the first `ls` reads EFS, send the next command at 115200 baud. Require a UART drain during SPI and the complete marker from the shell. |
| `once` | SSI receive-ready stays low until chip select is released. A full retry and a second read for verification succeed. The shell tests pass. |
| `persistent` | Three attempts time out at the same byte. The block driver reports EIO and PID 1 dies with SIGBUS. The test checks the exception frame against the P17 hardware log. |
| `ssi` | Return `0x221` at command index 22, then withhold RX at index 249 on the next read of the same chunk. Require two complete reads, one recovery report and a working shell. |

On this EFS, the instruction lies at file offset `0x3956c`. IRIX requested 16 KiB starting at file offset `0x38000`, EFS block `0x1423`. In the simulated ROMFS this read starts at flash address `0x002a7600`. The timeout occurs at byte index `0x4f` including six command bytes. With the P17 ROM, a forced SSI timeout reproduced all reported PID 1 registers. Injecting only the USB packet completed the boot. These results demonstrate a failure path, while the original physical trigger remains unknown. The model omits the RP2040 instruction timing.

For a different EFS, set `IP64_BOOT_IO=ssi` and `IP64_SSI_ADDRESS` on
the emulator process to target a particular 256-byte fast-read command.
Use the address in the packed test cartridge. For the 48 MiB SDK image
from the [V6 incident](../ip64/romfs.md#diagnosing-ssi-read-errors),
`0x23000 + 0x27e800 = 0x2a1800`. With the RTL8150 hub fixture, V6
reproduced the original EFS block, request length and PID 1 fault at
`0x0fa2b320`. V7 completed the read and the DHCP and ping checks with
both 60 and 250 PI cycles. The simulation replays register responses.
It does not model their electrical cause.

### Initial stack at exec

IRIX builds the argument vector in a K2 window. `pas_addstackexec`
transfers those pages directly to the process. On the VR4300, bit 12 of
the virtual address selects a different index in the 8 KiB D-cache.
In a failing boot the window ended at `0xc009d000` and the user stack
ended at `0x7fff8000`. The shell read an argument count of zero when
starting `/etc/mntproc`. The same symptom affected `kill.sh`.

The [IP64 overlay](../ip64/board.patch) selects IRIX's `VM_VACOLOR`
allocation path in `elfexec`. The frontend observes its `kvpalloc` call
and return using addresses from the matching kernel ELF. For each
successful allocation it compares bit 12 at the end of the window with
that of `DEFUSRSTACK_32`. Normal boots require a nonzero count and
`wrong=0` in the `EXEC` trace summary.

### Stack page copies at fork

The frontend gets `copy_locked_page` and `page_copy` from the companion ELF. During the shell workload it checks the two color arguments against bit 12 of the child stack address. The normal kernel must perform at least one such copy and every observed copy must match. A shell that survives a child fault still fails the test.

The trace watches the 128 KiB below `DEFUSRSTACK_32`. With shared IRIX 6.5
utilities, the observed page at fork was `0x7ffee000`, 72 KiB below
`0x7fff8000`. The trace skips entry PCs when ares services an interrupt
or stalls the bus before executing the first instruction.

With P12 and P13 the test can fail even when the first commands succeed. In a P12 mode U run the stack page was at `0x7fff2000`. The guest passed `NOCOLOR` (0x80) for both colors. The copy to KSEG0 at `0x804dd000` left the return address `0x1000a2b0` dirty in the opposite D-cache index. At `0x1000e2bc` the shell read zero at `0x7fff2e7c` and returned to address zero. The [IP64 region patch](../ip64/board.patch) uses the same virtual color selection as the ordinary page fault path. This is a userspace failure after the shell prompt. The physical P12 stop after mounting EFS occurs earlier.

P14 passed all three modes at both 188 and 250 PI cycles. Each run observed eight stack page copies with the requested color and completed the shell commands. Both U runs also serviced all eight USB events.

For a negative control, keep the P12 ROM and ELF together and run the following command.

```sh
make native-ares-test ARES_IMAGE=irix-p12 ARES_MODES=U PI_CYCLES=188
```

## Reproducing the first ls failure

With the preserved P0-8 pair the following control run should fail.

```sh
make native-ares-test ARES_IMAGE=irix-p08 ARES_MODES=R PI_CYCLES=188
```

In the first process, `/lib/rld` reads the `ls` GOT entry at 0x10006720 in the delay slot at 0x0fb63ea8. The file word is 0x10006d90 at offset 0x6720. In P0-8 the physical address was 0x003ba720. The other cache index had a dirty copy of that word, last written by the SPI reader's byte store at 0x80004c70. RDRAM still held zero. The user mapping missed, filled from RDRAM and returned zero. The load at 0x0fb73034 then dereferenced zero. The second invocation read the expected value.

In GOT records each cache sample gives the tag hit, word, dirty mask and last store PC. Only interpret data on a tag hit. SAVE, RESTORE and LOOKUP track the P0-7 group pointer. VN records compare the P0-8 `vn_rele` call, `splhi` entry and return with the hardware register snapshot. No instruction or data is injected by these probes.

P0-9 synchronizes the caches around [EFS reads](../ip64/romdisk.c). The first GOT load now sees 0x10006d90 in RDRAM and returns it in v0. Both listings, `uname -a` and `expr 40 + 2` passed in T, R and I at both latencies. The whole-cache operation is conservative and has a cost on every block read. The physical P0-8 kernel panic with EPC 0x83f00000 and the P0-7 address error did not occur in ares. Their causes remain unconfirmed.

## Controlled reproduction of the P0-9 kernel panic

Mode F is a separate fault injection test. It selects R and waits for the first `ls`. Only this mode alters a guest instruction, and only in the emulator's I-cache. The Z64, EFS and RDRAM copy of the instruction remain intact.

```sh
make native-ares-test ARES_IMAGE=irix-p09 ARES_MODES=F PI_CYCLES=188
```

At the matching `vn_rele` call with SP `ffffcba0` and A0 `8020a780`, the test changes `0c00384e` to `0c80384e` at `800c951c`. This redirects the call from `8000e138` to `8200e138`, beyond installed RAM. The emulated CPU reaches EPC `83f00000` with RA `800c9524`, Cause `00000008`, BadVAddr zero and SR `00008103`. The P0-9 general register dump matches the physical report. The stack PTE differs. Changing the same bit in a disposable ROM before boot instead caused an earlier panic, before the shell.

This demonstrates one way to obtain the hardware trace. It does not identify the cause of the failure or prove that a bit flipped on the console. The test is specific to these kernel addresses and fails if the call site or register signature changes.

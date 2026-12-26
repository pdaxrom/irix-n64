# IP64 bring-up on Nintendo 64

IP64 is a project-local identifier. A search of the IRIX 6.5.7m sources found no IP64 board or CPU_IP64 constant. The board has one VR4300, **8 MiB of RDRAM** and an N64cart. The ROM header requires the Expansion Pak. The kernel rejects smaller memory handoffs.

## Build

Run `make` or `make macos` for the [local IDO build](ido/README.md). This uses [lboot on macOS](lboot/README.md) and [mkfs_efs](efs/README.md) to produce a kernel, ROM and minimal root filesystem. Use `make n64` or `make rom` for the kernel and ROM alone. `make measure` and `make audit` work directly on the local kernel. The short commands use macOS even when `INDY` is set. Both the local and native builds use the same IP64 sources and libdragon ROM recipe.

### Native IRIX build

An Indy running MIPSpro builds the kernel. See [host requirements](native/README.md). Put the original tree in `orig/`. On a fresh Indy account, run `make native-upload` once. Skip that step if `~/irix657m-o32` already contains the uploaded sources. IP20 is an optional comparison build.

Both machines need Git for unified diffs. The workstation needs the N64 toolchain, libdragon, a local ReBSD checkout and the N64cart firmware sources for host tests. The commands below show the defaults for local paths.

```sh
export INDY=user@indy
export N64_INST="$HOME/Library/n64-toolchain"
export REBSD="$HOME/Work/N64/retrobsd"
export N64CART="$HOME/Work/N64/N64cart"
make check-patches
make native-upload      # fresh Indy account only
make native
make native-measure
make native-test
```

| Target | Action |
|---|---|
| check-patches | Apply the IRIX, lboot and USB diffs to private copies on the workstation. |
| native-check-indy | Check that the SSH destination is set. |
| native-package or package | Create the private out/indy.tgz source archive locally. |
| native-upload | Create a fresh source tree on the Indy from that archive. |
| native-ip20 | Build the 4D40_O32 comparison kernel on the Indy. |
| native-board | Transfer the board sources and build IP64 on the Indy. |
| native-fetch | Copy the linked ELF to out/unix.n64. |
| native-master | Fetch the IP64 master.c reference into out/native/master.ip64.c. |
| native-compare-lboot | Compare the generated IP64 tables and module list with the saved native reference. |
| native-rom | Build out/irix.z64 using the installed libdragon n64.mk. |
| native | Build and fetch the native kernel, then run native-cart-kit with the native root filesystem. |
| native-n64 | Run native-board, native-fetch and native-rom in order. |
| native-measure | Report ELF headers and section sizes. Use PT_LOAD MemSiz for static RAM. |
| native-audit | Require the IP64 entry, EFS, UART, Count timer and USB path. Check for workstation drivers. |
| test-cart | Test the cartridge registers, ROMFS operations and EFS protection on the workstation. |
| native-test | Run host, symbol and QEMU checks. Include each EFS case when INDY is set or its fixture is cached. |
| native-test-efs | Require the EFS mount, file read and process 0 wakeup test. |
| native-rootfs | Build out/irix.efs from installed Indy files and extract init for inspection. |
| native-net-rootfs | Build out/net.efs with the Indy's installed network tools and a native build of Proclaim. |
| native-ares-test | Boot the existing native ROM and EFS in ares. |
| native-ares-net | Test USB Ethernet in ares with the native ROM and out/net.efs. |
| native-ares-io | Run six cartridge I/O fault tests with the native ROM and out/irix.efs. |
| native-cart-kit | Stage the ROM, EFS and local SHA-256 manifest in out/n64cart without accessing a device. |
| native-diag-rom | Copy the current ROM and matching GDB symbols to out/irix-diag.z64 and out/irix-diag.elf. |
| native-test-user | Boot the minimal root with polled and IRQ UARTs, check PID 1 and drive the terminal from the shell. |

### Source patches

Keep `orig/` read-only. [Compiler fixes](common/compat.patch) apply to the common kernel. [Platform changes](ip64/platform.patch) configure IP64. [Board changes](ip64/board.patch) apply last to fresh copies under `IP64O32bootarea/overlay`. Each patch uses unified diff context. A missing hunk stops the build. [Offline lboot](common/lboot.patch) uses its own copies. The [empty equipment table patch](ip64/empty-edt.patch) applies to generated `master.c` only when the table is empty.

`make check-patches` stages the affected files from `orig/` in `out/patch-check/` and applies the source patches in build order. It checks the login and suattr patches and prepares the multiuser EFS prototype. It also prepares [ReBSD controller input](ip64/joybus.patch), the [ReBSD USB transport](ip64/usbecm.patch) and the [host register adapter](tests/usb.patch). Check the generated equipment table during the Indy link and the [headless ares patch](ares/headless.patch) with `make ares`.

The [Indy build](ip64/build) creates a private tree in `~/irix657m-o32/ip64` with its own headers, product, lboot, plans, logs and `irix/kern/IP64O32bootarea`. It reuses the host build scripts. It compiles shared code for `IP64_O32` with `-DIP64 -DSP -DR4000`, 4 KiB pages, o32 MIPS II C and MIPS III assembly. Changes to common configuration inputs trigger a rebuild and preserve the previous area. Inspect `ip64/logs/native` for the board link.

[Product rules](ip64/configure), the [target list](ip64/targets) and [system file](ip64/system) exclude the workstation motherboard, GIO/HPC, VME, EISA, SGI DMA controllers, 8254, external cache, ECC/parity handlers, Zilog serial, LANCE, WD93 and SCSI disk paths. IRIX retains generic I/O mapping, STREAMS, pseudo-terminals, the BSD stack and compatibility stubs. Some unused subsystem names remain in diagnostics. IRIX 6.2 cfe needs [a placeholder array](ip64/empty-edt.patch) for the empty equipment table. The exported count stays zero.

[The ROM makefile](Makefile) delegates ELF processing, IPL3, packing and metadata to libdragon. There is no resident ReBSD loader.

## N64cart

The [ROM build](Makefile) uses the unmodified libdragon IPL3 header. Both the ROM and cartridge kit targets verify `80 37 12 40` (PI Domain 1 pulse width `0x12`).

* **UART** uses 115200 8N1. The driver reads CART_ID at 0x1fd01030 and HW_CAPS at 0x1fd01034. It checks TX_FREE before each byte. The 4 KiB TX ring and TXIM service live in the cartridge firmware. RX interrupts use a 256-byte software ring, drain at most 64 bytes per interrupt and acknowledge by rewriting UART_CTRL with IRQ_EN and the old QUIET bit. Software ring overflow increments `n64_rx_drops`. Early output uses bounded polling. The [STREAMS driver](ip64/cartuart.c) passes received data to the IRIX line discipline. It queues unsent bytes until TX_FREE returns.

  The PL011's 32-byte RX FIFO fills in 2.78 ms at line speed. A single
  256-byte flash transfer can mask CART interrupts for longer than this.
  The [flash driver](ip64/flash.c) drains RX into the same ring every
  64 SPI bytes and every 16 busy polls during programming or erase.
  It keeps PI ownership and leaves IRQ acknowledgement, USB service and
  STREAMS wakeup to the normal interrupt path. `make ares-io` exercises
  UART input during an EFS read in the `overlap` case.

* **Root storage** defaults to `root=romfs://irix.efs` with read-only EFS. Set `root` in the [SRAM environment](ip64/bootenv.md) to select another MISC file. Supply an EFS partition image with its superblock at byte 512. Keep the SGI volume header outside the file. The [reader](ip64/romfs.c) checks the length, sector chain, terminating self-link and EFS magic before publishing the size. A 2 KiB table holds every 4 KiB sector number for images up to 4 MiB. This removes flash map reads into the process stack during file I/O. Larger images index every 32nd sector and follow links between entries. Data always goes directly to the caller’s buffer. [SPI transactions](ip64/flash.c) read up to 256 bytes while holding PI and restore quad mode. The [block driver](ip64/romdisk.c) registers `/hw/disk/root`. The [ROMFS mount](ip64/romfs.md) provides file access at `/romfs` and locks the selected image. `rootrw=1` requests writes through EFS. The root image must contain an empty /hw directory for the hwgfs mount. An absent or rejected image stops startup before vfs_mountroot. The minimal and network roots also need a `/var` directory. Boot requires no swap partition.
* **USB networking** uses the ReBSD CDC ECM transport from `sys/mips/n64/n64cart_usbnet.c` (tested source revision 3d527db9). [The adaptation](ip64/usbecm.patch) selects ECM and connects the PI and interrupt functions. [The IRIX adapter](ip64/usbn.c) uses ether_attach, mbufs and deferred receive delivery. USB and UART share CART/IP3. Early code starts the USB controller on capable boards. The device initialization path calls usbnattach when the transport is active. The [ares network test](ares/README.md#usb-network-test) exercises `ifconfig`, `ping`, `route` and Proclaim against an isolated peer. On a physical 8 MiB N64, `usbn0` exchanged ICMP with the Mac Internet Sharing bridge in both directions, including 1500-byte IP packets. The kernel dedicates the USB controller to ECM during the session.

* **USB host** is an opt-in [SRAM setting](ip64/bootenv.md#usb-mode).
  Both build paths stage the ReBSD `sys/usb` core, descriptor parser, task
  queue, hub driver, `umass`, Bulk-Only transport and disk interface
  header from `$(REBSD)` under `out/usbh/` (tested at
  `da32076f`). The [IP64 host controller driver](ip64/usbhost.c) shares
  the ECM driver's PI accessors. An IRIX service thread runs the ReBSD
  task queue, polls the root port and collects hub change reports from the
  RP2040 interrupt IN endpoints. The thread releases PI before sleeping or
  calling back into the USB core. Only host mode allocates the core and
  starts the thread.

  A [host Ethernet driver](ip64/usbnet.c) connects one RTL8150 or CDC
  ECM adapter to the same IRIX `usbn0` interface. The worker services
  transmit and receive between disk requests and relinquishes the shared
  endpoint on an empty receive poll. See [adapter requirements and DHCP](ip64/bootenv.md#usb-ethernet-adapters).

  The [IRIX disk driver](ip64/usbdisk.c) queues strategy requests from
  the buffer cache and raw `biophysio` on this same thread. It serializes
  SCSI commands with hub exploration on the shared RP2040 EPX endpoint.
  The [ReBSD adaptation](ip64/umass.patch) keeps the upstream SCSI and
  Bulk-Only code. ReBSD splits large transfers at 128 KiB and requests
  a cache flush for write-back devices after each successful strategy
  write. On disconnect, queued requests fail, the buffer cache is
  invalidated and the hardware graph nodes are removed. Reattaching
  creates fresh nodes. See the [ares tests](ares/README.md#usb-host-test).

  The [partition scanner](ip64/partition.patch) uses ReBSD's MBR and
  GPT code. Each partition has its own raw and block devices. The
  [IRIX FAT driver](ip64/fat.c) uses the ReBSD FAT16 and FAT32 core
  with [VFAT name creation](ip64/vfat.h). IRIX EFS and the swap manager
  can use separate partitions on the same drive. See [USB storage](ip64/usb-storage.md)
  for mount commands, limits and removal instructions.

### Shutdown and warm restart

Every bootable EFS profile includes the IRIX administration commands.
The [initpkg scripts](efs/initpkg.patch) run `sync`, then ask PID 1 to
change run level. The [inittab entries](efs/inittab.power) invoke
`uadmin 2 0` for level 0 and `uadmin 2 1` for level 6. Both use
`A_SHUTDOWN` so IRIX can stop processes and flush the filesystems before
`mdboot` transfers control to the [board code](ip64/IP64.c).

Both build paths assemble `$(REBSD)/sys/mips/n64/rom_restart.S` with the
libdragon toolchain. On a warm restart the kernel disables USB, UART
interrupts, MI sources and VI, and checks the PI and cartridge mapping.
ReBSD's routine copies the current ROM's IPL3 into SP DMEM and jumps to
`0xa4000040` with the original TV standard in `s4` and the warm flag in
`s5`. The ROM reloads its own ELF with the existing SRAM settings.

See [shutdown and RESET](ip64/romfs.md#shutdown-and-reset) for the limits
of a physical reset and [the ares tests](ares/README.md#power-tests) for
the checks on the emulated cartridge.

### USB Ethernet queues

On transmit, [usbn0](ip64/usbn.c) uses the IRIX `if_snd` queue in the
same way as ReBSD's `ether_output_enqueue` and `usbnstart`. The driver
prepends the Ethernet header to the mbuf chain, using `m_hasroom` or
a small header mbuf. Up to 16 chains can wait behind one active frame.
Only the active frame uses a contiguous 1,514-byte transmit buffer.
When the queue fills, the driver reports `ENOBUFS` to the network stack.

The controller retains the frame through the last bulk IN transaction,
including a zero-length packet when required. Its completion callback
runs with PI locked. The IP64 PI lock cannot be acquired twice, so
`usbn_poll` starts the next frame immediately after the controller
releases PI. A rejected submission stays at the head of the queue until
a poll retries it. The interface watchdog drops pending traffic if the
controller still refuses it. A USB reset releases the active buffer
and discards queued frames. Stopping the interface discards queued
frames and lets any active transfer finish.

The [ECM adaptation](ip64/usbecm.patch) reads `USB_CTRL` after posting
the first IN packet while still owning PI. The firmware masks the RP2040
USB interrupt and sets bit 15 when an endpoint completes. A write to
switch DPRAM byte order can overwrite that bit. Reading the register
rearms the interrupt so a pending OUT completion signals CART/IP3 again.
Later packets already have this read at the end of the controller poll.

The driver queues up to eight received frames in
an IRIX `ifqueue`. It allocates an mbuf for each frame with
`m_vget(M_DONTWAIT)`. The first frame schedules a callout for the next
tick. When the eighth complete frame fills the queue, the controller
leaves EP1 OUT unavailable. The host retries the next USB transaction
after a NAK. The callout detaches the batch under the queue spinlock,
releases the lock and rearms EP1 before taking the interface mutex.
It then calls `ether_input` in arrival order. A busy PI bus defers
the rearm to the next tick. Reset clears the pending rearm.

The previous single buffer dropped a 98-byte ICMP reply when a 60-byte
frame was still awaiting delivery in ares. The [multiuser test](ares/README.md#multiuser-console-test)
runs `ping` inside a Telnet session so the same interface carries TCP
and ICMP together.

### Writable /var

After mounting `/hw`, process 0 mounts a second EFS filesystem from
`/hw/disk/var` on `/var` with `MS_NOSUID` and creates `/var/adm` before PID 1.
[The board patch](ip64/board.patch) reuses the SGI RAM disk formatter in
`io/ram.c`. The formatter uses IRIX `bbset` and `bbclr`, matching the
byte-oriented map in `efs_bitmap.c`. The word-oriented helpers on big-endian
MIPS leave the root directory block available for a second allocation.
The [sparse block device](ip64/vardisk.c) starts with two 4 KiB pages.
The first contains the superblock, allocation bitmap and root inode.
The formatter writes the root directory through the block device after
the inode table. Unused inode blocks between the two need no RAM.

The SGI `GOOD_INODE_TOTAL` estimate scales with the disk size. IP64
rounds up to an inode block and adds 32 slots for system files, with
a minimum of 44 slots. EFS reserves inode numbers 0 and 1. Use
`df -i /var` to check the remaining file count as well as free blocks.

| RAM disk limit | Inode slots | Usable inodes | Data blocks (512 bytes) |
| ---: | ---: | ---: | ---: |
| 32 KiB | 44 | 42 | 50 |
| 128 KiB | 72 | 70 | 235 |
| 512 KiB | 188 | 186 | 974 |
| 1024 KiB | 340 | 338 | 1960 |
| 2048 KiB | 648 | 646 | 3931 |

Unallocated pages read as zero. Each new page is allocated when IRIX
writes the corresponding blocks back to the device. The EFS cache uses
additional memory. Deleting a file frees EFS blocks for reuse. Backing
pages on the standard image stay allocated until reset, when all changes
under `/var` disappear.

The [development kernel](dev/README.md) enables `VAR_COMPRESS=1`.
[IP64](ip64/varcomp.h) uses the ReBSD `sys/disk/ramcomp.c` codec for
1 KiB blocks after the first page. Each block occupies zero to
four 256-byte units. Uncompressible blocks use the original bytes. The
driver packs occupied units into 4 KiB pages and frees empty trailing
pages when blocks shrink or are overwritten with zeros. Removing a file
does not send a discard request from EFS. A write reserves space for its
uncompressed result before modifying storage. Low memory can still
cause a write to fail. The kernel also needs a block map and a shared
compression workspace. The EFS size limit stays the same in both modes.

Use `make cart-kit VAR_COMPRESS=1` to try this on the standard kernel or
`make sdk-rootfs VAR_COMPRESS=0` for an uncompressed development build.
The native kernel accepts the same switch. `make test-varcomp` exercises
partial writes, incompressible data, checksums, failed allocations and
page release on the host.

The standard kernel defaults to 128 KiB (32 pages), including filesystem
metadata. To change it, run `make rom VAR_KB=256` or
`make native-n64 INDY=user@indy VAR_KB=256`. The IDO and MIPSpro development
images share a 1 MiB default with or without the N64 SDK. Override it with
`make dev-rom DEV_VAR_KB=512` or pass `DEV_VAR_KB` to `make dev-rootfs`
or `make sdk-rootfs`. The limit must be a multiple of
4 KiB between 32 and 2048 KiB. At the upper bound the one-block bitmap
covers all 4096 sectors. The limit reserves no space for future writes,
so leave headroom on the 8 MiB console.

### Compressed swap

The development kernel registers `/hw/disk/zram` with IRIX `addkswap()`
before PID 1 starts. The standard kernel leaves it off by default.
Use these build settings to change either profile.

```sh
make sdk-rootfs ZRAM_KB=1024 ZRAM_LIMIT_KB=384
make sdk-rootfs65 ZRAM_KB=2560 ZRAM_LIMIT_KB=512
make sdk-rootfs ZRAM_KB=0
make rom ZRAM_KB=1024 ZRAM_LIMIT_KB=384
make native-n64 INDY=user@indy ZRAM_KB=1024 ZRAM_LIMIT_KB=384
```

`ZRAM_KB` sets the logical capacity in KiB. Zero disables the device.
Positive sizes must be multiples of 4 up to 8192. `ZRAM_LIMIT_KB` caps
RAM used for page contents, in multiples of 4 from 4 to the logical
size. Lower both settings together for a device smaller than its default RAM cap.
`VAR_COMPRESS` controls the RAM disk independently.

The [IRIX 6.5 IDO profile](dev/README.md#irix-65-source-build) defaults
to 2560 KiB of logical swap and a 512 KiB RAM cap. Raising the logical limit allows IRIX to
grant more reservations. The compressed store still grows one page at a
time, up to the physical limit. Each additional 512 KiB of logical swap
costs 5760 bytes of fixed storage for slot state, block lengths, checksums
and the unit map. The allocator also needs space for the original 4 KiB
page while reserving a slot. Check `peak` and `full` in the ares
`ZRAM` report before increasing the physical limit.

IRIX still selects pages, handles faults and owns the swap bitmap.
The [swap hooks](ip64/board.patch) reserve room for one uncompressed
4 KiB page before committing a slot. If the pool is full or a nonblocking
allocation fails, IRIX can try another device or reclaim memory. A
successful read leaves the swap copy intact for shared or clean pages.
`sm_free()` and `sm_dealloc()` release the corresponding slots.

The [swap store](ip64/zram.h) shares the [ReBSD codec and packing
code](ip64/varcomp.h) with `/var` and has its own page pool. Its payload
starts at zero. Empty blocks use no storage. The driver packs the other
blocks into 256-byte units and returns unused 4 KiB pages to the kernel.
The index and kernel code take space even when the pool is empty.
Compression costs CPU time during page-out. By default all swap traffic
stays in RAM. You can add a [USB swap partition](ip64/usb-storage.md#additional-swap)
at a lower priority.

On the development images, `swap -l` shows logical space in 512-byte
blocks. Incompressible pages can exhaust the RAM limit while logical
slots are still free. Leave room for the active working set, the
framebuffer and `/var`.

Run `make test-varcomp` for host tests and [`make ares-zram`](dev/README.md#compressed-swap-test)
to exercise the IRIX pager on an emulated 8 MiB N64.

### Comparing cartridge modes

P0-11 reached a shell on the console with polling and USB disabled. P12 and P14 used CART interrupts and USB. P14 mounted hwgfs and reached the PID 1 startup code. The kernel then reported `init died (why = 2, what = 0xb)`. The original panic only identifies SIGSEGV. It does not establish which instruction ran or whether the ELF entry point was reached.

**P15 hardware baseline.** On a physical 8 MiB N64 with N64cart firmware 1.13 and ROM Manager 2.0, the polling build reached single-user mode and ran `ls`, `ls -l /` and `uname -a`. The last command returned `IRIX IRIS 6.5-IP64_O32 03170519 IP64`. This confirms a successful boot with the normal 4 KiB STREAMS monitor stack, 8 KiB interrupt stack, no selector and no preliminary lookup of `/etc/init`. The P15 image lacked a writable utmp database, a password file and csh. The shell works despite those startup messages.

**P16 on hardware.** With the same cartridge and root image, the console reported `IP64 UART=IRQ USB=off`. PID 1 started a single-user shell. Both `ls -l /` and `ls -l` listed the root directory, `uname -a` matched P15 and `expr 40 + 3` returned `43`. This run confirms interactive UART input with RX interrupts enabled. It leaves USB and simultaneous interrupt handling untested on this build.

Use the same root image and firmware for each test. For local builds, pass the same option to `make n64`, `make test` and `make ares-test`. For native builds, use `make native-n64`, `make native-test` and `make native-ares-test`. Preserve the ROM and ELF together before changing modes.

| Image | Make option | UART | USB | Capability mask |
|---|---|---|---|---|
| P15 | `CART_POLL=1` | Poll | Off | `0xfffdf7ff` |
| P16 | `CART_USB=0` | RX interrupts | Off | `0xfffff7ff` |
| P17 | Default | RX interrupts | On | `0xffffffff` |

The options mask detected capabilities. With polling enabled, USB defaults to off because both devices share CART/IP3. All three builds keep the firmware TX buffer. The images from this comparison have identical executable code. In the loaded kernel, P16 differs from P15 only by `CAP_IRQ` in `n64_cart_mask` at `0x801b2df0`. P16 and P17 differ by `CAP_USB` in the same word. The ROM checksums also change.

```sh
make native-n64 CART_USB=0
make native-diag-rom DIAG_NAME=irix-p16
make native-test CART_USB=0
make native-ares-test CART_USB=0
```

The polling build skips the two IRQ-only QEMU cases. In ares, the full-capability cart must still report `IP64 UART=IRQ USB=off` under P16 and issue zero USB writes. Keep the root image unchanged when testing on the console. Capture the UART mode, the first shell commands and any PID 1 exception report.

| Verified file | SHA-256 |
|---|---|
| P15 ROM | `1be502543a45864d503a062f1964de9f9ce50d66851ccea4132a46ccba980898` |
| P16 ROM | `9bb8f56c51415d8d8f04ab31cff09d21a1b71b9b17d1e693d3326cc158cc5d06` |
| P17 ROM | `aab176d6beba4ff59d6a00b8d3ceace14e09f73d37bf8d237b2efe97bcaa7f5f` |
| P18 ROM | `834f84fe1dd09a38108d6ac8ac570eaab83b6b09e1c1811b679ef49a51efe630` |
| Minimal EFS | `37d8023ee67a1b442c7f95d5f19586f87b44495d9e82081559e2dae6734fd741` |

**P17 USB comparison.** The P17 ROM matches the earlier P15 auto build byte for byte. Start it with the same minimal EFS and a USB data cable connected to the host. Check for `IP64 UART=IRQ USB=on`, the shell prompt and a successful `ls -l /`. The boot banner reports the detected capabilities. Check enumeration separately on the host. The kernel advertises `N64cart CDC ECM` with host MAC `02:64:00:00:00:01` and device MAC `02:64:00:00:00:10`. The USB device ID alone is ambiguous because the ROMFS firmware also uses `1209:6800`. Stop ROMFS access before starting the kernel.

The minimal EFS lacks network commands. `make net-rootfs` builds `out/macos-efs/net.efs` locally. `make native-net-rootfs INDY=user@indy` builds `out/net.efs` on the Indy. Both network images include `ifconfig`, `ping`, `route`, `proclaim` and [network configuration](efs/README.md#usb-networking). Each EFS image is 4 MiB. The cartridge driver defaults to `romfs://irix.efs`. Keep the baseline intact while comparing P16 and P17.

### P17 page fault and P18 I/O reporting

On a physical N64 with a USB host connected at boot, P17 reached PID 1. macOS selected configuration 1 and attached the CDC ECM interface with the expected MAC. IRIX then reported `SIGBUS` with `ut_code=5` (`EIO`). The Indy's static init starts at `0x4055e0`. Its instruction at `0x405628` calls `0x43956c` in `.init`, giving the recorded return address `0x405630`. The target is inside the executable load segment. `Cause=8` and `BadVAddr=EPC=0x43956c` identify a TLB load miss fetching that instruction. The VM propagates a failed file read through `SEXC_BUS` in `os/as/fault.c` and `SIGBUS` in `os/trap.c`.

The same P17 ROM booted without the USB cable. Connecting the host at the shell brought up the CDC ECM interface on macOS. The console ran `ls -l`, `uname -a` and `ls -l /dev` after connection. This establishes enumeration and UART use together. It does not identify which part of the physical read path failed during the earlier boot.

P18 keeps the USB startup order, PI timing and stack sizes. On a transmit or receive timeout the [flash reader](ip64/flash.c) releases chip select, restores quad mode and verifies both bits. It retries the entire read command once at the same flash address and destination. Other failures and a second timeout propagate to the block driver. The [ares fault tests](ares/README.md#pid-1-read-failures) exercise both outcomes.

Capture the first `IP64 I/O` line, including any following `recovered` or `EFS block` line. A normal read prints nothing. The SSI timeout fields give the physical flash address, byte index within the SPI command including its header, last SSI status and CART interrupt count. The EFS error fields give the partition block number, requested byte count and IRIX errno. The physical flash addresses depend on ROMFS allocation.

### P18 hardware failures and P19 flash access

On two P18 boots, each failed EFS request followed a `quad off` report with byte count zero. The driver had sampled `SYS_CTRL` at PI address `0x1fd0100c` before starting the next SPI command. Firmware 1.13 (`5078b87`, `fw/n64_pi.c`) returns a zero high halfword and the 16-bit control register in the low halfword. The idle value includes chip select high and quad mode (`0x11`) plus the manager's save settings. The high halfword of `0x100c0000` violates this interface. The other sample, `0x4`, lacks both idle bits.

| EFS block | Bytes requested | Control sample | Observed result |
|---|---|---|---|
| `0x125e` | `0x4000` | `0x00000004` | PID 1 exits in `icode` before executing init |
| `0x1009` | `0x3a00` | `0x100c0000` | `ls /sbin` reports that rld could not open `/dev/zero` |
| `0x0178` | `0x4000` | `0x00000004` | `ls /` reports a bus error |

Injecting each control value separately in ares reproduced these three failures on P18. This identifies the path from the bad sample to EIO. The source of the bad sample on hardware remains open.

P19 records two consecutive matching idle samples before USB startup. Each SPI command requires an exact match within four samples, including the save settings. The first recovered malformed sample produces `SYS_CTRL resampled` with the accepted control word in `count` and the rejected word in `status`. A persistent mismatch returns EIO before any write to `SYS_CTRL`. The driver also checks the SSI status and data widths. An out-of-range data word follows the same bounded retry path as an SSI timeout.

The VR4300 interrupt mask only protects the CPU. While the flash driver owns PI, it also gates the RP2040 USB interrupt through `USB_CTRL` and rearms it before releasing PI. Neither write requests a controller reset. The kernel keeps the PI timing, USB startup order, framebuffer and stack sizes unchanged. Test with the USB host connected before power-on. Capture the first `IP64 I/O` line and any subsequent EFS errors. The minimal root has no `ifconfig`. With the network root, use `/usr/etc/ifconfig usbn0` to inspect the interface.

### First boot on hardware

For N64 SDK 2.0L with IDO 7.1 or MIPSpro 7.30, follow the [SDK cartridge and compiler
guide](sdk/README.md). The instructions below use the standard cartridge kit.

Install the Expansion Pak for 8 MiB total RDRAM. Allow 15 MiB free in ROMFS for the default pair. Keep the USB Ethernet link private and have the [login credentials](ip64/console.md#build-and-boot) ready. The minimal `make ido-cart-kit` and native kits need 6 MiB and give direct shell access on UART.

Run `make` for the local build. For the native build, run `make native INDY=user@indy` and use `out/n64cart` in the first `cd` below. With the native kernel and rootfs already cached, `make native-cart-kit` works offline. The following commands assume an initialized cartridge in USB ROMFS mode. Stop if either name already exists. Keep the existing manager, firmware and configuration. Do not format the cartridge or write a raw flash image.

```sh
cd out/macos-efs/n64cart
cart="${N64CART:-$HOME/Work/N64/N64cart}/utils/usb-romfs"
shasum -a 256 -c SHA256SUMS
"$cart" list
```

Upload only the two files below. The kernel looks for the exact name `irix.efs` in the root directory. Leave the manifest on the workstation. Use a separate directory for readback so the originals stay intact.

```sh
(
    set -e
    umask 077
    "$cart" push irix.efs irix.efs
    "$cart" push irix.z64 irix.z64
    "$cart" list
    check=$(mktemp -d ../cart-check.XXXXXX)
    "$cart" pull irix.efs "$check/irix.efs"
    "$cart" pull irix.z64 "$check/irix.z64"
    cd "$check"
    shasum -a 256 -c ../n64cart/SHA256SUMS
)
```

1. Wait for both checks to print `OK`. Close any USB ROMFS clients. IP64 takes over the cartridge USB controller for ECM during boot. Use the separate UART for the console.
2. Open the serial terminal **before** launching the ROM. For example, replace `PORT` below with the UART device name. In picocom, press Ctrl+A then Ctrl+X to exit.

   ```sh
   picocom -b 115200 -d 8 -p n -s 1 -f n --logfile ../ip64-uart.log /dev/cu.usbserial-PORT
   ```

3. Power on the N64 with the cartridge installed. Hold B during an autoboot countdown to return to ROM Manager. In the root directory highlight `irix.z64` and press A. Leave cheats off. Use TV Mode **Auto**. To pass [boot variables](ip64/bootenv.md) select **SRAM 1Mbit** with a manager that supplies the IP64 record. Empty SRAM selects 320 × 240 at 16 bits. The single-user framebuffer mirrors the UART console. There is no boot selector or startup key.
4. The default macOS kit boots in multiuser mode. Set [`initstate=s`](ip64/bootenv.md#boot-mode) to use the authenticated single-user console. For the default boot, look for these milestones in order. Other messages and free page counts may appear between them.

```text
IRIX 6.5.7m o32 IP64 (N64): mlsetup
Starting IRIX VM
romfs://irix.efs bytes=00a00000
EFS root mounted read-only
IRIX PID 1: starting icode
IRIS console login:
```

The minimal shell still warns about the missing password database and csh. Errors creating utmp or utmpx indicate a problem with `/var`. At the prompt run `/sbin/uname -a` and `/sbin/expr 40 + 2`. Look for `IP64` and `42` respectively. If boot stalls, keep the complete serial log, including any `FAULT` line. No `mlsetup` means the UART path and ROM handoff are still unconfirmed. With `romfs://irix.efs unavailable`, check the root filename, file type, readback and SPI access.

### Framebuffer and RDRAM refresh

The physical N64 reached the IRIX shell with the P0-11 build. The serial log showed zero inherited VI horizontal timing, running NTSC timing after initialization, PI pulse width `0x12` and the expected kernel text checksum `78f23153` before and after the selector. The first `ls`, long listings of `/` and `/dev`, `uname -a`, `ls /bin` and two invocations of `expr` all worked. This run used polling with USB disabled.

P0-10 still panicked on the first `ls` with the longer PI pulse. Its uncached text checksum was `67f08d7f` after the selector, while the original ELF and ares both gave `16558d07`. The hardware reported a reserved instruction at `8005dc00` in `hwgfs_allocnode`. The P0-10 ELF contains `26b5651c` there, a valid `addiu`. The mismatch predates VM startup and all EFS reads.

N64cart Manager revision `5078b87` clears all 14 VI registers in `rom/src/ext/shell_utils.c`. The normal libdragon IPL3 handoff leaves them alone. [RDRAM refresh](https://n64brew.dev/wiki/RDRAM) uses horizontal sync pulses from VI. Earlier IP64 kernels left VI off during the three-second selector and throughout the session. Since P0-11 the kernel starts VI immediately after clearing BSS and checking the RAM size. It uses the ReBSD PAL, NTSC and MPAL progressive timings selected by the IPL TV type. In progressive mode VI interrupts remain masked. The interlaced mode enables the VI source to change the scanout origin on alternating fields.

The [IP64 framebuffer](ip64/video.c) uses a single uncached RGBA5551 or RGBA8888 buffer and the installed libdragon 8 × 8 font. The [video modes](ip64/console.md#video-modes) provide 40 × 26 or 80 × 56 cells. Scrolling uses a character shadow and repaints changed cells. With the [multiuser root](ip64/console.md), the TV switches from boot output to an independent keyboard session when getty opens `/dev/tport`.

### Normal boot

The build uses the IRIX stack allocator and default 4 KiB STREAMS monitor stack. The initialized 8 KiB interrupt stack is independent. [The native makefile](Makefile.indy) also replaces the old diagnostic objects in cached Indy archives from the configured IRIX sources. This keeps incremental builds consistent with a clean build.

The kernel reads the UART IRQ and USB capabilities from N64cart. The `IP64 UART=` message reports the selection. No stack color override, wired TLB dump, text checksum pass, panic interception or init path substitution runs at boot. To save a named copy with matching symbols, use `make diag-rom DIAG_NAME=irix-local` for the local build or `make native-diag-rom DIAG_NAME=irix-indy` for the fetched kernel. The ROM copies are byte-identical to `out/irix-ido62.z64` and `out/irix.z64`, respectively.

The [EFS strategy](ip64/romdisk.c) keeps cache synchronization around reads into mapped buffers. In [ares](ares/README.md), the first dynamic `ls` previously saw stale data through a user D-cache alias. This failure was reproducible independently of the physical VI issue.

### Serial terminal

Connect at **115200 8N1**, with local echo and hardware flow control off. Send CR for Enter. The [multiuser image](ip64/console.md) sets Ctrl+C for interrupt at every UART and TV login. The single-user images retain the Indy's saved settings with DEL for interrupt, Ctrl+H for erase, Ctrl+U for kill and Ctrl+D for EOF. To use Ctrl+C for interrupt and DEL for backspace, run the following command. Quote the caret strings because this shell accepts a bare caret as a pipe.

```sh
/sbin/stty intr '^C' erase '^?'
```

The cn driver selects the `ttyd1` hwgraph vertex on major 65. On first open, ipcu pushes the native [stty_ld](../orig/irix/kern/io/stty_ld.c) module. This provides canonical editing, echo, signal delivery, output processing and noncanonical reads. The driver implements termio requests, an initial 80×24 UART window, window changes with SIGWINCH, flush, software flow control and ordered output. The stream head translates older termio and termios calls. The generic IRIX sy driver behind `/hw/tty` gives `/dev/tty` access to the calling session's controlling terminal even on read-only EFS.

IP3 schedules the STREAMS read queue after draining the RX FIFO. If the interrupt arrived on the idle stack, the driver leaves the ring for the STREAMS timer because [spinunlock_qmonitor](../orig/irix/kern/io/streams/strmon.c) requires a current kernel thread. The timer also polls legacy firmware and retries writes when TX space becomes available. A drain waits for the software queue to reach the cartridge. The interface does not expose the physical transmitter's shift register, modem control or BREAK generation.

The firmware fixes the speed. IRIX 6.2 `stty -a` displays 1800 for the output speed because [the legacy baud encoding](../orig/irix/kern/sys/ttydev.h) reserves that value for rates it cannot represent. Keep the host terminal at 115200.

## CPU and exception path

[entry.s](entry.s) keeps interrupts disabled and BEV set during initialization. It jumps through the uncached KSEG1 alias before using the stack, clears the tags for the 8 KiB D-cache with 16-byte lines and the 16 KiB I-cache with 32-byte lines, selects cacheable noncoherent KSEG0 and returns there to enter IRIX [mlsetup](../orig/irix/kern/os/startup.c#L505).

[early.c](early.c) clears BSS and reads the libdragon boot information at 0xa4000000. If that word is unrecognized it tries the legacy IPL word at 0xa0000318. It writes five trampolines through KSEG1 and invalidates the matching instruction cache lines before clearing BEV. The offsets are 0x000 for TLB refill, 0x080 for XTLB, 0x100 for cache errors, 0x180 for general exceptions and 0x200 for the optional interrupt vector. The bootstrap masks all six RCP sources at MI. No RCP driver is active.

The CPU invalidates and reads back exactly 32 TLB pairs using 4 KiB pages and distinct VPN2 values. A controlled BREAK checks the general handler and eret. The first read of 0xffffa000 triggers a load miss. The refill handler installs the prepared processor data area (PDA) in slot zero, sets Wired to one and retries that load. The odd half remains invalid. The kernel checks the test word and reads back the mapping. It publishes the KSEG0 pointer in pdaindr[0].pda, plus physmem, maxclick and the primary cache sizes.

Until IRIX installs its own handlers, only these two synchronous probes can resume. Unexpected faults save the vector, Cause, EPC, BadVAddr and Status at physical 0x400, print a report using an emergency stack and halt. Cache errors stay uncached, save CacheErr and ErrorEPC at 0x41c and 0x420 and halt. The UART uses control register 0xbfd01000, TX_FREE bit 1 and data register 0xbfd01004, following ReBSD's N64cart contract.

## IRIX VM and interrupts

The [Indy makefile](Makefile.indy) builds private copies of the assembly header, TLB operations and SPL code. The o32 IP64 PTE uses the low 26 bits for EntryLo. Wired entries, drop-ins and exception handlers mask out the software bits without moving the PFN or cache flags. After checking slot zero, entry code sets Wired to NWIREDENTRIES (8), initializes CP0 Context for the IRIX o32 page table and keeps PageMask zero.

[The context switch overlay](ip64/board.patch) keeps three extra instructions on each side of each indexed TLB write in `resume()`. This preserves the spacing of P0-11 for the wired stack, PDA and incoming translations without the old diagnostic entry point. The build [checks the linked instructions](tests/resume.awk). The P12 console log ended after the EFS mount, before confirmation of the hwgfs mount. The ares interpreter updates CP0 registers directly and cannot establish whether pipeline timing caused that stop.

IP64 uses a direct-mapped 8 KiB D-cache with 4 KiB pages. Two virtual addresses for the same page can select different cache indices. Both kernel builds enable the IRIX `_VCE_AVOIDANCE` paths and [startup](ip64/board.patch) sets `vce_avoidance` with two cache colors. This covers file mappings as well as the initial stack at `exec()` and the [stack copy at fork](../orig/irix/kern/os/as/region.c). The [ares regression test](ares/README.md#stack-page-copies-at-fork) checks the arguments as the guest runs.

The [startup patch](ip64/board.patch) replaces PROM and chipset discovery. The first free page follows the wired PDA. The original `initmasterpda()` installs the IRIX refill and general exception vectors. The IP64 cache-error vector remains uncached. IRIX runs `tlbinit()`, including low-memory table allocation, `node_meminit()`, `meminit()` and heap setup. Then `t0init()` creates sthread0 and returns its stack pointer. Entry code switches stacks, sets PDA_CURKERSTK and calls [main](../orig/irix/kern/os/main.c). The early init table initializes the scheduler, callouts and the clock.

[IP64 intr](ip64/IP64.c) runs on the IRIX interrupt stack through VEC_int. [spl0](ip64/board.patch) enables only the following CPU lines.

| VR4300 line | IRIX name | Service |
|---|---|---|
| IP0 | CAUSE_SW1 | `timein()` acknowledges the software interrupt and handles pending callouts. |
| IP2 | CAUSE_IP3 | The RCP handler checks MI pending and mask bits for [AI playback](ip64/audio.md) and interlaced VI fields. |
| IP3 | CAUSE_IP4 | The shared CART handler checks UART and USB. The mask depends on hardware detection. |
| IP7 | CAUSE_IP8 | `r4kcount_intr()` reprograms Compare. Scheduler ticks call IRIX `clock()`. Fast timeouts install `fastick_maint()` via `setkgvector()`. Both clocks share the counter. |

After `allowintrs()` and `spl0()`, the [checkpoint](ip64/board.patch) records available memory and returns immediately when the cartridge root is present. Only the no-disk test requests a KSEG2 page with `kvpalloc(1, VM_VM | VM_NOSLEEP, 0)`, checks both ends, releases it with `kvpfree()` and requests a software interrupt. It waits up to one Count second for software dispatch and at least two timer interrupts, then reports the free page snapshot and ticks in hexadecimal over UART. The CPU then continues into `postintrinit_tbl`. The [timer tuning patch](ip64/board.patch) checks divisors against the 46,875,000 Hz Count clock and allows the standard 1,000 Hz fast timer. The MI unmasks VI for interlaced output and AI while a playback port is active. Other RCP sources stay masked.

## System threads and root mount

IRIX creates hwgraph in `device_driver_init()` during early initialization. The post-interrupt table starts the reaper and callout infrastructure. IRIX continues through `io_init`, device initialization, `init_tbl`, `io_start` and `io_reg`. The static kernel runs without a sash-provided Kernname. The expected module loader warning means that runtime symbol loading is unavailable.

In `devinit()` IP64 registers `/hw/disk/root` for the [cartridge image](ip64/romdisk.c) or the selected [USB partition](ip64/usb-storage.md#booting-from-usb). The [root checks](ip64/rootcheck.h) verify the graph path, root directory vnode, device, filesystem name and read-only flag. After the initial read-only mount, [bcheckrc](ip64/romfs.md#checking-the-root-at-boot) checks EFS. Only `rootrw=1` requests a writable remount.

After the mount, `p0init()` creates process 0. The initial system thread launches unmountd, async_call and sched and exits. Process 0 mounts hwgfs. Only the debugger-controlled EFS fixture reads `/probe` and sleeps in `ip64_wait_for_init()`. On the minimal root, `sd_init(1)` initializes the dump thread and skips swap registration for the zero-length swap configuration. The child of `newproc()` checks its PID and prepares the original IRIX `icode`. The [proc1 patch](ip64/board.patch) applies the IP64 interrupt mask when entering user mode. IRIX takes the exece trap from `icode` and loads the program through its ELF loader.

## Minimal userspace

For the local build, [prepare the inputs](efs/README.md#prepare-the-input-files-once), then run `make -j6 test-user` to build the minimal root and run the userspace tests. Use `make ido-rootfs` for the image alone or `make -j6 test` for the full suite. Use `make net-rootfs` to add the network tools in a separate image. These commands use `out/macos-efs/` and require no SSH access.

With the native kernel built, run these commands on the workstation.

```sh
make native-rootfs INDY=user@indy
make native-test-user
```

The [prototype](ip64/root.proto) and the Indy's `mkfs_efs` create a fresh 4 MiB regular file under the private build tree. The workstation caches `out/rootfs.tgz`. To refresh it after changing hosts or installed binaries, run `make -B native-rootfs INDY=user@indy`. Keep the image and SGI binaries private. For N64cart the two files are `out/irix.z64` and the separate MISC file `out/irix.efs`. The 8 MiB `out/user.bin` is only simulated flash for QEMU.

The three static IRIX 6.2 executables come directly from the Indy. The table records the tested files using POSIX cksum.

| Installed file | ABI and ISA | Bytes | Checksum |
|---|---|---:|---:|
| /sbin/init | o32 MIPS II | 250460 | 501585669 |
| /sbin/sh | n32 MIPS III | 198788 | 1259685596 |
| /sbin/sulogin | o32 MIPS II | 209500 | 4221053178 |

The root also includes four static utilities (`cat`, `grep`, `sed`, `expr`) and six dynamically linked utilities (`ls`, `uname`, `stty`, `wc`, `echo`, `date`). All ten come from the Indy's `/sbin`. The image includes its o32 MIPS II `/lib/libc.so.1` and `/lib/rld`. The `/usr/bin` and `/usr/lib` links avoid duplicating these files. The test uses absolute paths so shell builtins cannot stand in for installed executables.

The image supplies `/etc/init -> ../sbin/init`, `/bin -> sbin`, a single-user inittab, UTC and the Indy's `/etc/ioctl.syscon`. Supplying the console settings avoids an attempt to recreate them on read-only EFS. The three console names in `/dev` resolve to one `/hw/console` vertex. With writable EFS the stock IRIX 6.2 init can replace those links with the `cn` character device. On subsequent read-only boots IP64 allows opening the existing console (58, 0) for output, including shell redirection with `O_CREAT`. The filesystem still checks access permissions. This lets `init` start the services that redirect output to `/dev/console` while the root stays read-only.

**Use the single-user images on a trusted test console only.** There is no password database or authenticated login. The installed init creates utmp and utmpx under `/var/adm`, warns about the missing account database, enters single-user mode and falls back from the absent csh to the installed sh. This path skips sulogin. The network image starts Proclaim during sysinit.

## Physical layout

For current video reservations see [the mode table](ip64/console.md#video-modes). The board computes the kernel boundary from kend and aligns the PDA to the D-cache color of 0xffffa000. Ranges below are half-open for the normal build tested as `irix-p14.z64`. Recheck the ELF after changes.

| Range | Use |
|---|---|
| 0x000000–0x004000 | Vectors, IPL data, exception record and emergency stack |
| 0x004000–0x1d9000 | Kernel including BSS and the 8 KiB interrupt stack, rounded up to 4 KiB |
| 0x1d9000–0x1da000 | PDA alignment |
| 0x1da000–0x1db000 | Wired PDA |
| 0x1db000–0x7da000 | Contiguous input to IRIX VM |
| 0x7da000–0x7ff800 | VI framebuffer, 153,600 bytes |
| 0x7ff800–0x800000 | 2 KiB of page padding |

The single PT_LOAD segment occupies 1,919,256 bytes including BSS and ends at 0x801d8918. The interrupt stack starts at 0x801adfd0 in initialized data so BSS clearing cannot overwrite it. The main thread gets a separate stack from IRIX. There is no hole for a bootstrap stack at 3 MiB.

| Measurement in the 8 MiB guest | 4 KiB pages |
|---|---:|
| Physical memory | 2,048 |
| Reserved for the framebuffer, including page padding | 38 |
| IRIX physmem | 2,010 |
| Available before VM | 1,535 |
| IRIX maxmem | 1,504 |
| Free after the no-disk K2 and interrupt test | 1,477 |
| Free before vfs_mountroot | 1,399 |
| Free after mounting the EFS fixture | 1,397 |
| Free in process 0 after mounting hwgfs, before reading /probe | 1,389 |
| Free after sd_init on the minimal root with polling | 1,388 |
| Free in PID 1 before icode with polling | 1,389 |
| Free at the next shell read after the polled UART and utility tests | 909 |

The kernel snapshots use `global_freemem_calculate(0)`. The debugger checks the single node's counter against the PID 1 snapshot before sampling it again at the shell. The QEMU run retained 909 pages with polling and 908 with IRQs. These values depend on workload and timing.

## Tests and limits

The test requires qemu-system-mips64, timeout and mips64-elf-gdb. Override QEMU and TIMEOUT as make variables if needed. A temporary copy without IRIX .mdebug avoids a GDB 16 reader failure. [smoke.gdb](smoke.gdb) starts at the kernel entry on QEMU Malta with a VR5432. IRIX rejects the revision advertised by QEMU's R4000 when built without JUMP_WAR. The VR5432 model exercises the MIPS III paths without changing that check. It does not model the VR4300 caches or N64 peripherals.

Five baseline cases cover the DMEM handoff, legacy fallback, refusal of 4 MiB, an unexpected BREAK at the PDA load and IRQ-capable UART setup. The fallback case uses exactly 8 MiB of guest RAM and runs for at least 152 ticks. The other cases use larger Malta backing RAM so GDB can supply the DMEM word at physical 0x04000000. The IP64 limit stays at 8 MiB. GDB checks the early probes, BSS boundaries, boot order, stack switches, K2 address, memory counters, SPL masks, SW1 acknowledgement and `lbolt`. In the UART case GDB adds a simulated IP3 bit to the Cause argument during a real SW1 interrupt and checks RX rearming at the accessor. The Malta cart window is ROM.

### EFS integration test

Run `make test-efs` to build the local kernel and boot the 1 MiB probe in QEMU. This uses the macOS `mkfs_efs` and needs no `irix-root/` directory.

For the native build, run `make native-test-efs INDY=user@indy` after fetching the kernel. The Indy formats a newly created 1 MiB regular file in a private build directory using [this prototype](tests/efs.proto). The image contains `/hw` and a five-byte `/probe` file. The workstation caches it in `out/probe.efs`. [The host utility](tests/root.c) uses N64cart's own writer to put the partition in a fragmented `irix.efs` file inside `out/flash.bin`. The fixture stays outside both the ROM and guest RAM. Subsequent calls to `make native-test` use the cached image offline.

[The flash adapter](tests/flash.gdb) intercepts only `ip64_flash_info` and `ip64_flash_read` in the running guest. It copies requested byte ranges from the host file into the caller's buffer. The 8 MiB guest runs the kernel ROMFS reader, block driver, EFS and hwgfs. [The debugger checks](tests/mount.gdb) observe actual entry into pdflushdaemon, do_unmount, async_call_daemon and sched, verify block I/O before process 0 starts, then check the mount state and the bytes `IP64\n` read via `vn_rdwr()`. The test also waits for process 0 to wake after two one-second sleeps and checks the clock counters. The production boot leaves the probe path empty. For K2 buffers the adapter uses the guest page table to split writes at page boundaries because debugger memory writes cannot take a guest TLB miss.

[The userspace test](tests/user.gdb) checks the boot order, the switch to user mode at 0x10000000, exece, elfexec and the first instruction of init. The reference init starts at 0x004055e0, loads argc from the stack and calls getpid as its first syscall. GDB checks that the caller receives PID 1 back in user mode. It follows the child that calls exece for `/sbin/sh`.

[Case 8](tests/init-fault.gdb) redirects the guest PC to unmapped address `0x01234000` after the first instruction of the installed init. The test requires a fatal SIGSEGV, the saved EPC and BadVAddr, the register line and entry into `prom_autoboot`. This fault exists only in the debugger session.

[The terminal test](tests/tty.gdb) supplies command lines on reads from stdin. Case 6 polls the UART. Case 7 [raises the saved IP3 cause bit](tests/tty-irq.gdb) during real clock interrupts, including an interrupt on the idle stack. A GDB read watchpoint advances the simulated FIFO as the cart driver reads each byte. Both cases briefly clear TX_FREE and require the same output buffer to be retried. They check line erase and kill, echo control, noncanonical input, window size, /dev/tty redirection, Ctrl+C, Ctrl+D and a pipeline. After changing VMIN, restore EOF explicitly when switching back to canonical mode because IRIX uses the same termio slot for both.

In case 6 the shell waits 300 ticks before the first character. The test delivers one byte, checks the STREAMS thread stack and observes the echo buffer before allowing the rest of the line. Both cases read the current kernel thread at `n64_getc` and check that SP falls inside its 4 KiB stack. The IRIX allocator zeroes the stack at creation. After the shell tests the first 2,132 bytes remained zero in both runs. This is a sample of stack contents and cannot measure peak usage exactly. The [process group check](tests/vpgrp.gdb) compares the group table entry, lock address, saved register and lookup arguments before reading the first command.

[The output checks](tests/tty.awk) require the exec traps and results for the installed utilities. Look for `test-6.log` and `test-7.log` in `out/ido-62/out/` for the default local build or `out/` for the native build. The date command exercises the guest clock, which has no RTC synchronization in this test. Both modes copy and truncate a file in `/var`. Case 7 speeds up IRIX buffer writeback in the debugger and checks that the disk allocates more pages within its limit.

```text
# /sbin/expr 40 + 2
42
# /sbin/cat /etc/inittab | /sbin/grep init | /sbin/wc -l
             1
# /sbin/sed s/init/IP64/ /etc/inittab
is:s:IP64default:
```

Host tests use the firmware ROMFS writer (tested revision 33f0295) to create a fragmented image with synthetic EFS superblock fields. They exercise bounds checks, failed reads, corrupt chains, UART backpressure, RX rearming, a shared USB interrupt and ECM endpoint transfers. They do not mount EFS. See [USB networking](efs/README.md#hardware-verification) for results from a physical console.

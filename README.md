# IRIX on Nintendo 64

The separate [HexyCore IP63 port](hexy/README.md) builds IRIX 6.5.7m for
big-endian MIPS II O32. It reaches a single-user shell from EFS in
Verilator and on a [Tang Primer 20K Dock](hexy/TANG.md) using `sd0p20:/unix`.

**IP64** is the local board name for the 8 MiB Nintendo 64 with the Expansion Pak. On a physical N64 with N64cart firmware 1.13, [P15 and P16](n64/README.md#comparing-cartridge-modes) booted to a single-user shell and ran `ls -l /` and `uname -a` using the standard IRIX stacks. P15 polled the UART. P16 received input through UART interrupts. Both ran with USB disabled.

In QEMU the IRIX 6.5.7m o32 kernel mounts a read-only EFS root and [a sparse 128 KiB EFS volume at `/var`](n64/README.md#writable-var), starts the Indy's unmodified IRIX 6.2 `/sbin/init` as PID 1 and runs ten stock SGI utilities through a STREAMS terminal over the emulated UART. The N64cart backend supports UART, `romfs:/irix.efs` and USB CDC ECM for `usbn0`.

## Build on macOS

Run `make` from the repository root. It builds the IP64 kernel, packages the ROM with libdragon and formats a 13 MiB EFS root with [TV, UART and Telnet logins](n64/ip64/console.md) and [FTP file transfers](n64/ip64/console.md#ftp-file-transfers). Keep the USB link private because Telnet and FTP send passwords in clear text. This is also the default when `INDY` is set. For a parallel build, run `make -j6`.

Before the first build, put the IRIX sources in `orig/`, install the [local toolchain prerequisites](n64/ido/README.md#inputs) and [supply the installed IRIX files](n64/efs/README.md#prepare-the-input-files-once) in `irix-root/` or set `IRIX_ROOT`. Include the network files, [ReBSD input sources](n64/ip64/console.md#build-and-boot) and the [NTP archive](n64/efs/README.md) for the default image. The first build fetches the IDO compiler sources and SGI headers if needed. Both private input directories and the generated files stay outside Git.

The macOS and IRIX builds share the patches and o32 assembly in [n64/common](n64/common/). [n64/native](n64/native/) contains the IRIX build scripts. Workstation builds write generated files under `out/`, including native reference tables in `out/native/`.

| Command | Result |
|---|---|
| `make`, `make macos` or `make cart-kit` | Kernel in `out/ido-62/out/unix.n64`, verified `irix.z64` and `irix.efs` in `out/macos-efs/n64cart/` |
| `make stage` or `make upload` | Copy and patch the IP64 sources locally in `out/ido-62/` |
| `make master` or `make ido-master` | Generate the [lboot configuration](n64/lboot/README.md) in `out/ido-62/sysgen/` |
| `make compare-lboot` | Verify the generated tables and ordered modules against the [IP64 configuration checksums](n64/lboot/README.md#optional-comparison-with-irix) |
| `make board` | Link the IP64 kernel in `out/ido-62/out/unix.n64` |
| `make fetch` | Export the full kernel ELF as `out/irix-ido62.unix` |
| `make ip20` or `make check-ip20` | Build the [IP20 size baseline](n64/native/README.md) in `out/ip20-62/out/`. The check also verifies the configuration |
| `make n64`, `make rom` or `make ido` | Local kernel, `out/irix-ido62.z64` and `out/irix-ido62.elf` without a root filesystem |
| `make diag-rom` | Save an extra ROM and ELF pair as `out/irix-ido62-diag.*`. Set `DIAG_NAME` to choose a basename |
| `make measure` | Report the local kernel's ELF headers and section sizes |
| `make audit` | Check the local kernel's symbols and TLB restore sequence |
| `make rootfs` | Default multiuser EFS in `out/macos-efs/multi.efs` |
| `make ido-rootfs`, `make ido-cart-kit` | Minimal single-user test EFS in `out/macos-efs/irix.efs` or its cartridge kit |
| `make dev-rootfs` | [Development ROM and 27 MiB EFS](n64/dev/README.md) with IDO 7.1 |
| `make sdk-rootfs` | IDO 7.1 and N64 SDK 2.0L. The [SDK root size](n64/dev/README.md#choose-the-sdk-root-size) defaults to 32 MiB. Use `make sdk-rootfs SDK_ROOTFS_KB=49152` for 48 MiB. |
| `make rootfs65`, `make ares-rootfs65` | [Standalone o32 IRIX 6.5](n64/dev/README.md#irix-65-source-build) with a source-built runtime linker. The 16 MiB EFS boots without a guest compiler or SDK. |
| `make sdk-rootfs65`, `make ares-sdk65` | The same system with IDO 7.1, IP64 headers, a source-built product query and N64 SDK 2.0L. The separate EFS defaults to 48 MiB. |
| `make usb-rootfs65`, `make ares-usb-full` | [1 GiB USB EFS](n64/dev/USB.md) with the o32 system, manuals, package installer, IDO 7.1, C++, SDK 2.0L and N64 Kit 5.2. |
| `make sdk-cart-kit65` | Stage the verified IRIX 6.5 [cartridge pair](n64/sdk/README.md#prepare-the-cartridge-on-the-mac) and SHA-256 manifest in `out/dev/sdk20l-irix65/n64cart/`. |
| `make check-sdk-headers65` | Rebuild IP64 `netstat` on the Mac using the installed SDK image headers and libraries, then compare it with the installed command. |
| `make ares-dev65` | Check the headers, then compile and run `hello` at `-O0` through `-O3`, SGI's `echo` and the [native audio example](n64/dev/irix65/altone.c) inside the 6.5 SDK image. |
| `make ares-libm65` | Test the [Open64 math library](n64/dev/README.md#o32-math-library) and the o32 assembler, archive and object tools in ares. |
| `make ares-audio` | Run SGI examples against [IP64 libaudio, KDSP and N64 AI](n64/ip64/audio.md). Check the [four-port mixer](n64/ip64/audio.md#mixer) and verify the DAC samples in ares. |
| `make dev-rootfs COMPILER=mipspro73` | [MIPSpro 7.30 for IRIX 6.2](n64/dev/README.md#choose-the-guest-compiler). Use `make sdk-rootfs COMPILER=mipspro73` to include N64 SDK 2.0L. Both include `sysinfo`. Add `MIPSPRO_LMUTIL=1` for the [FLEXlm utilities](n64/dev/README.md#mipspro-system-id-and-optional-flexlm-utilities). |
| `make ares-initstate ares-sdk-initstate` | Boot both profiles with the default, single-user and explicit multiuser settings |
| `make ares-commands ares-sdk-commands` | Change a test user's password, run [console commands](n64/ip64/console.md#console-commands) and verify login after a read-only restart |
| `make ares-ftp ares-sdk-ftp` | Exercise both IRIX FTP programs, home directories, uptime and RAM disk inodes with read-only and writable roots |
| `make route`, `make proclaim` | Static o32 networking tools in `out/ip64-user/` |
| `make ntpdate` | Build the SGI Freeware o32 client for [time synchronization after DHCP](n64/ip64/console.md#time-synchronization) |
| `make hostname` | Build SGI's `/usr/bsd/hostname` for [multiuser startup](n64/ip64/console.md#host-name) |
| `make syslogd` | Build SGI's `syslogd`, `logger` and `mknod` for [multiuser logging](n64/ip64/console.md#system-log) |
| `make inetd`, `make telnetd` | Build the IRIX daemons for [Telnet login over USB Ethernet](n64/ip64/console.md#telnet-login) |
| `make process-tools` | Build `ps`, `kill`, `killall` and the procfs startup tools in `out/ip64-user/` |
| `make net-rootfs` | Network EFS image with automatic DHCP in `out/macos-efs/net.efs` (set `DHCP=0` for static configuration) |
| `make multi-rootfs`, `make check-multi` | Build or verify the 13 MiB network EFS with SGI getty, login, [console commands](n64/ip64/console.md#console-commands), [process tools](n64/ip64/console.md#processes), [df, du, hinv and top](n64/ip64/console.md#system-monitoring) and matching `/unix` |
| `make multi-cart-kit` | [Multiuser ROM and EFS](n64/ip64/console.md) in `out/macos-efs/multi-cart/`. Use an isolated link for Telnet and FTP. |
| `make test` | Host checks and QEMU tests using the local kernel and EFS images |
| `make test-efs` | Boot the EFS probe in QEMU without installed IRIX files |
| `make test-user` | Test PID 1 and the UART shell in QEMU with the minimal EFS root |
| `make ares-test` | Build and boot the local ROM in [ares](n64/ares/README.md#running-the-test) |
| `make ares-multi` | Test simultaneous logins, Joybus input and all four [video modes](n64/ip64/console.md#video-modes) |
| `make ares-net` | Test USB Ethernet with the network EFS in ares |
| `make -j4 ares-usbhost` | Test [USB host mode](n64/ares/README.md#usb-host-test), including hubs, disk I/O, reconnects and boot-time role selection |
| `make test-hid`, `make ares-hid` | Test [USB keyboards, mice, touchpads and gamepads](n64/ip64/console.md#usb-hid-input), including composite receivers and hotplug on the 8 MiB machine |
| `make -j4 ares-umass` | Run just the IRIX raw and block I/O tests with a simulated USB flash drive behind a hub |
| `make -j4 ares-volumes` | Exercise [USB partitions](n64/ip64/usb-storage.md), FAT16, FAT32, VFAT names, EFS and swap with MBR, GPT and backup GPT |
| `make -j4 IRIX65=1 ares-sdk-volumes` | Test [fdisk, GPT, mkfs, fsck](n64/ip64/usb-storage.md#disk-utilities), mounts and swap from the SDK shell |
| `make -j6 ares-usbroot` | [Copy the SDK with efscopy and boot from a 512 MiB USB EFS](n64/ares/README.md#usb-root-test) on the 8 MiB machine |
| `make ares-power` | Test [warm IPL3 restart, shutdown and RESET](n64/ares/README.md#power-tests) on disposable emulated flash |
| `make ares-romfs` | Test [cartridge file access and EFS root selection](n64/ip64/romfs.md) across four ares boots |
| `make ares-io` | Run six cartridge I/O fault tests with the minimal EFS in ares |
| `make native INDY=user@indy` | [Native IRIX build](n64/README.md#native-irix-build) with MIPSpro and smake, kernel in `out/unix.n64` and verified pair in `out/n64cart/` |
| `make native-n64 INDY=user@indy` | Build the kernel on the Indy, fetch it to `out/unix.n64` and package `out/irix.z64` locally |

Both complete builds write a local `SHA256SUMS` manifest. Neither accesses the cartridge.

The short targets use macOS even when `INDY` is set. For the [native IRIX build](n64/README.md#native-irix-build), use the `native-` prefix. Only `make native-upload INDY=user@indy` transfers the initial source archive. `make native-n64` then runs `native-board`, `native-fetch` and `native-rom` in order.

## Boot and test

The standard and development images boot in multiuser mode. Leave `initstate` unset or set `initstate=2` for separate UART and TV logins. Set [`initstate=s`](n64/ip64/bootenv.md#boot-mode) for a single-user shell on UART. Use the root password from `out/macos-efs/accounts/passwords` in either mode.

The default is `root=romfs://irix.efs`. A [boot variable](n64/ip64/bootenv.md) can select another image or a [USB EFS partition](n64/ip64/usb-storage.md#booting-from-usb). The [ROMFS driver](n64/ip64/romfs.md) mounts the cartridge at `/romfs` and protects the active EFS file.

The kernel starts with a read-only root. Only `rootrw=1` requests a writable remount after the [EFS startup check](n64/ip64/romfs.md#checking-the-root-at-boot). Update the kernel and root image together to use this feature.

To switch off the console, run `halt` as root, wait for `IP64 halted` on UART or TV, then use the power switch. Run `reboot` to reload the current ROM through IPL3. The [physical RESET button](n64/ip64/romfs.md#shutdown-and-reset) can leave a writable volume dirty.

* [Build a native IRIX program on the N64](n64/dev/README.md#build-a-native-irix-program-on-the-n64) with IDO 7.1, run the resulting o32 ELF and save it on writable EFS.
* [Use the N64 SDK on a physical console](n64/sdk/README.md) to compile C, link libultra, build a ROM and save it to N64cart from IRIX.
* [Test native compilation in ares](n64/dev/README.md#test-in-ares) with `make ares-dev`. Use `make ares-sdk` to compile Nintendo 64 SDK 2.0L demos in the guest and boot the resulting ROMs. Both default to IDO 7.1 and accept `COMPILER=mipspro73`.
* [Compare compiler memory by stage](n64/dev/README.md#compiler-memory-by-stage) with `make -j2 ares-cc-rss`. This boots both toolchains on the same 8 MiB kernel and counts shared physical pages once.
* [Prepare the N64cart and boot from ROM Manager](n64/README.md#first-boot-on-hardware) with an Expansion Pak and a serial terminal.
* [Select the display resolution and depth](n64/ip64/bootenv.md) through N64cart save SRAM.
* [Choose USB Ethernet or access a USB disk directly or through a hub](n64/ip64/bootenv.md#usb-mode) with `usbmode`. The default is `device`.
* [Bring up USB Ethernet on the console](n64/efs/README.md#usb-networking) or [run the isolated DHCP, route, DNS and ping test in ares](n64/ares/README.md#usb-network-test).
* [Read the feasibility assessment](N64-feasibility.md) for constraints on an unmodified root filesystem.
* [Reproduce the optional IP20 size baseline](n64/native/README.md) independently.

Run `make -j6 test-user` locally or `make native-test-user INDY=user@indy` after building the native kernel. Each creates a 4 MiB [minimal EFS root](n64/README.md#minimal-userspace) from installed SGI files and boots it on QEMU Malta with a VR5432 and exactly 8 MiB RAM. GDB supplies flash reads and UART input for both the polled and interrupt-driven tests. The single-user test image gives direct shell access to the console. It contains no account database. On an 8 MiB N64, the network image exchanged pings in both directions with a Mac over N64cart USB Ethernet. A complete IRIX installation still needs hardware testing.

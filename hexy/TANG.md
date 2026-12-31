# Boot IP63 on the Tang Primer 20K Dock

## microSD and BIOS

The test system runs big-endian IRIX 6.5.7m with the o32 ABI. The dual-endian
firmware selects the byte order from the ELF header. The FAT16 partition
(`p1`) contains `HEXYLE.BIN` and `HEXYBE.BIN`. Both pass `argv` and `envp`
using the o32 calling convention. The EFS root on `sd0p20` contains `/unix`.

On a new card, reserve a separate 1 GiB partition (2,097,152 sectors of
512 bytes each) for the [IP63 image](README.md#build-on-linux-and-macos).
Back up your data and check the partition number and size before writing.
Write the entire `root.efs` image to the dedicated partition. This replaces
its contents. **Writing to the whole device will destroy the partition
table and BIOS.** After writing, compare the partition with the source image.

To update an existing EFS with the card in the board, boot
[rescue into RAM](rescue/README.md). The test card uses partition `p20`.
For a different card, substitute its partition number in the `select`
command. The [p20 scripts](sd/) depend on a specific partition layout
and copies of the original sectors. Before updating the test card, read
the [card image restrictions](tang/README.md#card-image).

## Boot

1. Connect to UART B at **115200 8N1**. For a second terminal, connect a
   monitor and a PS/2 keyboard. Use an isolated network with DHCP.
2. Press **Del** or **F2** to stop the BIOS countdown. After 15 seconds
   the test system defaults to `sd0p18:/vmunix`. Press **C** to enter
   the console.
3. Enter the following commands at the BIOS console. The settings last
   until reset.

```text
select sd0p20:/unix
setenv kernname=/unix
setenv initstate=2
setenv rootrw=1
printenv
boot
```

Check the output of `printenv` before running `boot`. By default, the
kernel takes the root partition from the path to `/unix`. An explicit
`root` setting takes precedence. On the test card, run `setenv root=sd0p20`
if `root` points to another partition. For single-user mode, run
`setenv initstate=s`.

If the BIOS starts in little-endian mode, expect `AUTO BE`. At run level 2,
the UART should display `IRIS console login:`.

## Log in and check the system

At run level 2, the UART (`/dev/ttyd1`) and display (`/dev/tport`) provide
independent sessions. Log in as `user` or `root` with the password from the
original SDK build. The initial passwords are in
`out/macos-efs/accounts/passwords` on the SDK build host.

```sh
uname -a
who -r
tty
hinv -v
/usr/etc/ifconfig te0
hxcheck stat
```

With the default settings, expect `IP63`, run level 2 and a DHCP address
on `te0`. The standard [network script](../n64/efs/multi/network) starts
`inetd`. Use the `user` account for Telnet (TCP port 23) and FTP (TCP port 21).
Both services send passwords in clear text. If you cannot connect, check
the [link status and RX DMA](tang/README.md#ethernet).

### SD and EFS counters

In the `HX SD DMA` line of `hxcheck stat`, `active=1` means the driver has
enabled the DMA queue. `queue` and `peak` show the current and maximum
queue depths. The `read` and `write` fields each show two counts since boot,
first the number of 512-byte sectors, then the number of successful DMA
commands. `fallback` counts synchronous requests, including those at startup.
When testing the card, watch for increases in `recovered` (completions
without the IRQ handler), `cancel` and `errors`.

With DMA enabled on the EFS root, the kernel submits full buffers for
asynchronous writes once at least 32 KiB of sequential data has accumulated.
EFS groups adjacent disk blocks. If the queue already holds eight or more
requests, the buffers follow the usual delayed write path. Call `fsync()`
to wait for writes to finish and check for errors. `O_SYNC`, `O_DSYNC`
and `O_DIRECT` bypass this mechanism.

On the `HX EFS` line, `pushes` counts early submissions and `deferred`
counts how often the queue depth delayed them. `clusters` counts all
asynchronous EFS write clusters and `sectors` gives their total size in
512-byte sectors. `errors` counts asynchronous write failures.

### Root filesystem and temporary files

The kernel initially mounts the root filesystem read-only. With `rootrw=1`,
`/etc/bcheckrc` checks EFS and enables writes through `uadmin 4 0`. Look for
`EFS root mounted read-write after check`. Check the mode with
`grep ' / ' /etc/mtab` or `hinv -v`. The mount table shows `rw` only after
a successful remount. If the check fails or you omit `rootrw=1`, the root
stays `ro`.

`/var` is a RAM-backed EFS of up to 2 MiB. `/tmp` points to `/var/tmp`.
Copy any files you want to keep before shutting down.

To test the compiler, run `sh /sdk/ip63-build`. It builds and runs `hello`
in `/var` and prints `IP63-IDO-OK`. Use `cc -32 -mips2 -old_ld` for your
own programs.

## Service startup

On a multiuser IRIX system, run `chkconfig` to list the startup flags.
All four are on by default. To keep DHCP and disable Telnet and FTP
logins, run these commands as root on the local console.

```sh
chkconfig inetd off
chkconfig -s
```

Run `chkconfig inetd on` to enable both services again. Changes take
effect at the next boot. Running services keep their current state.
The exit status reflects the flag state, with `0` for on and `1` for off,
even after successfully turning a flag off. A write failure returns `2`.

* `network` controls startup of both DHCP and `inetd`. The `lo0` interface stays up.
* `autoconfig_ipaddress` controls DHCP address assignment on `te0`.
* `inetd` handles Telnet and FTP.
* `syslogd` logs system messages.

Saving flags in `/etc/config` requires a writable EFS root (`rootrw=1`
and a successful EFS check). For a read-only image,
[set the flags when building the SDK](README.md#build-on-linux-and-macos).

## Shutdown

Log in as root, run `/etc/halt` and wait for `IP63 halted` on the UART
before turning off the power. `/etc/reboot` returns the board to ROM.
Stop the countdown again and select IRIX.

## If the BIOS cannot read EFS after a reset

IRIX sets `EFS_ACTIVE` (`0x7777`) when it mounts a clean EFS for writing.
A clean shutdown restores `EFS_CLEAN`. A reset or power loss can leave
the active flag set. The BIOS requires a clean EFS to read `/unix`, so
boot the kernel over UART. **This mode uses sd0p20 as the root partition.**
Check the partition number before booting.

On the Mac, use `out/ip63/out/unix.sd` from the same IRIX build and the
`uart-boot` loader from the [HG boot instructions](rescue/README.md#boot-rescue-over-hg).
Enter the BIOS console, type `hg` and release UART B.

```sh
umask 077
python3 hexy/tang/hg-boot.py out/ip63/out/unix.sd
"${PMAX:-../pmax}/build/tang-dock/uart-boot" --fast out/ip63/out/hg.elf \
  'dock:FactoryAIOT Pro' "out/ip63/check-$(date +%s)" --mips2 \
  --expect 'root password for Single User Mode' --console-timeout 600
```

The first boot runs `fsck_efs` without writing to the card. Wait for the
check to finish. If it reports read errors or damaged files, stop and
investigate. If only the superblock needs repair, open UART B at 115200 baud,
enter the root password and run `/sbin/uadmin 2 1`. Return to `hg`, generate
a new boot file with the command below, then repeat the `uart-boot` command
above.

```sh
python3 hexy/tang/hg-boot.py --repair-root out/ip63/out/unix.sd
```

`--repair-root` lets the standard `/etc/bcheckrc` script repair EFS with
`fsck_efs -g`. When you see `EFS root mounted read-write after check`,
log in as root and run `/sbin/uadmin 2 1` to unmount cleanly.
Then [boot IRIX from the card](#boot). Do not clear the flag manually.

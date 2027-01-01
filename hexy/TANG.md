# Boot IP63 on the Tang Primer 20K Dock

[Prepare the card](#microsd-and-bios) · [Boot](#boot) ·
[Log in](#log-in-and-check-the-system) · [Shut down](#shutdown)

## microSD and BIOS

The test system runs big-endian IRIX 6.5.7m with the o32 ABI. The dual-endian
firmware selects the byte order from the ELF header. The FAT16 partition
(`p1`) contains `HEXYLE.BIN` and `HEXYBE.BIN`. Both pass `argv` and `envp`
using the o32 calling convention. The EFS root on `sd0p20` contains `/unix`.

On a new card, reserve a separate 1 GiB partition (2,097,152 sectors of
512 bytes each) for the [IP63 image](README.md#build-on-linux-and-macos).
Back up your data and check the partition number and size before writing.
Write the entire `root.efs` from `out/ip63/multi/` to the dedicated
partition. This replaces its contents. **Writing to the whole device will
destroy the partition table and BIOS.** After writing, compare the partition
with the source image.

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
   until reset. Enter one line at a time and check `printenv` before `boot`.

```text
select sd0p20:/unix
setenv kernname=/unix
setenv initstate=2
setenv rootrw=1
printenv
boot
```

By default, the kernel takes the root partition from the path to `/unix`.
An explicit `root` setting takes precedence. On the test card, run `setenv root=sd0p20`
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

### Root filesystem and temporary files

Check `grep ' / ' /etc/mtab` for `rw` after a
[successful remount](ip63/storage.md#root-filesystem-and-temporary-files).
Save work outside `/var` and `/tmp` before shutting down.

To [test the compiler](efs/ip63-build), run `sh /sdk/ip63-build`. It builds
and runs `hello` in `/var` and prints `IP63-IDO-OK`. Use
`cc -32 -mips2 -old_ld` for your own programs.

### SD and EFS counters

For the `HX SD DMA` and `HX EFS` lines from `hxcheck stat`, see
[queue depth, transfer counts and errors](ip63/storage.md#sd-and-efs-counters).

## Service startup

Use [`chkconfig`](../docs/services.md) to check DHCP, Telnet, FTP and
logging. Saving changes requires a [writable root](ip63/storage.md#root-filesystem-and-temporary-files).
For a read-only image, [set the flags when building the SDK](README.md#build-on-linux-and-macos).

## Shutdown

Log in as root, run `/etc/halt` and wait for `IP63 halted` on the UART
before turning off the power. `/etc/reboot` returns the board to ROM.
Stop the countdown again and select IRIX.

## If the BIOS cannot read EFS after a reset

Follow [EFS recovery over UART](ip63/recovery.md) to check the existing
filesystem before attempting repairs. The recovery loader assumes `sd0p20`.

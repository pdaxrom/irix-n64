# IP64 root filesystems

## Inputs

The default build uses installed IRIX 6.2 o32 files alongside the original
6.5.7m sources in `orig/`. A header-only sysroot is insufficient.
For an image built from sources without an installed system, see
[IRIX 6.5](../dev/README.md#irix-65).

Choose one source for the installed files.

* Copy the installed tree to `irix-root/` or set `IRIX_ROOT` to its location.
  Keep paths relative to `/`. Include `sbin/init`, all absolute regular-file
  inputs in [root.proto](../ip64/root.proto), plus `etc/protocols`,
  `usr/etc/ifconfig` and `usr/etc/ping` for networking.
* Import a saved network image with `make efs-import IMPORT_EFS=/path/to/net.efs`.
  For minimal tests only, use `make efs-import-min IMPORT_EFS=/path/to/irix.efs`.
  Both commands create `irix-root/` and refuse to replace an existing directory.

The boot scripts need `sbin/sync`, `sbin/sleep` and `sbin/uadmin`.
Multiuser builds also need [commands and libraries](commands.mk),
`sbin/df`, `usr/bin/du` and terminfo entries for `ansi`, `dumb`, `vt100`
and `xterm` under `usr/share/lib/terminfo/`. If a group is incomplete,
the [host rules](host.mk) extract it from `eoe.idb` and `eoe.sw` in
`$INST_ROOT/IRIX/irix62/1/dist`. `INST_ROOT` defaults to `/Volumes/Distr/IRIX/inst`.

The first multiuser build fetches [NTP sources](../user/ntpdate/Makefile).
For offline use, cache the verified archive at `out/ntp-4.1.1b.tar.bz2`.

## Build and inspect

Run from the repository root with the [host toolchain](../ido/README.md#inputs).
All paths in the table are relative to `out/macos-efs/`.

| Command | Output |
| --- | --- |
| `make mkfs_efs` | Host tools `mkfs_efs` and `efscat` |
| `make ido-probe` | 1 MiB `probe.efs` for mount tests |
| `make ido-rootfs` | 4 MiB `irix.efs` with a direct UART shell |
| `make net-rootfs` | 4 MiB `net.efs` with DHCP. Pass `DHCP=0` for manual setup |
| `make rootfs` | 13 MiB `multi.efs` with logins, networking and the matching kernel |
| `make` | [Cartridge kit](../README.md#install-on-n64cart) in `n64cart/` |

The two 4 MiB images give direct shell access without authentication.
`make ido-cart-kit` stages the minimal image in the **same** `n64cart/`
directory as the default kit. Run `make` again to restore the multiuser pair.

```sh
make check-multi
out/macos-efs/efscat --space out/macos-efs/multi.efs
out/macos-efs/efscat out/macos-efs/multi.efs /etc/inittab
```

`efscat` reads a clean partition image and returns link text without
following symlinks. Run `make check-efs` to test the host formatter or
`make check-rootfs` to check the single-user images. To change the default
filesystem layout, edit [multi.patch](multi.patch) and the corresponding
[staging rules](host.mk).

## Service defaults

Multiuser images enable all four [`chkconfig` flags](../ip64/console.md#service-startup)
by default. For a read-only cartridge, pass a space-separated list of
flags to disable when building the image. For example, keep DHCP and
omit Telnet and FTP at boot.

```sh
make -j6 sdk-cart-kit65 CHKCONFIG_OFF=inetd
```

The same option works with `make`, `rootfs65` and `usb-rootfs65`.
HexyCore inherits the flags from the [full SDK image](../../hexy/README.md#build-on-linux-and-macos).

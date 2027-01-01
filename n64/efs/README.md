# IP64 root filesystems

## Inputs

The multiuser and single-user images share the same IRIX 6.5.7m
[commands and libraries](../dev/irix65/Makefile). Supply the
[original sources and host tools](../../docs/building.md) and an
[IRIX linker](../dev/README.md#irix-65). The system builds without an
installed IRIX tree. Only [SDK images](../dev/README.md#inputs)
require compiler and SDK media.

The first build downloads IDO 7.1, verified 6.5 headers, Open64 math
sources and [NTP sources](../user/ntpdate/Makefile). To supply the NTP
archive locally, place it at `out/ntp-4.1.1b.tar.bz2`.

## Build and inspect

Run from the repository root with the [host toolchain](../../docs/building.md).
All paths in the table are relative to `out/macos-efs/`.

| Command | Output |
| --- | --- |
| `make mkfs_efs` | Host tools `mkfs_efs` and `efscat` |
| `make ido-probe` | 1 MiB `probe.efs` for mount tests |
| `make ido-rootfs` | 4 MiB `irix.efs` with a direct UART shell |
| `make net-rootfs` | 4 MiB `net.efs` with DHCP. Pass `DHCP=0` for manual setup |
| `make rootfs` | 16 MiB `multi.efs` with logins, networking and the matching kernel |
| `make` | [Cartridge kit](../README.md#install-on-n64cart) in `n64cart/` |

The two 4 MiB images give direct shell access without authentication.
They omit `/etc/passwd` and `/bin/csh`. In single-user mode `init`
warns about both before starting `/sbin/sh` at the `#` prompt.
`make ido-cart-kit` stages the minimal image in the **same** `n64cart/`
directory as the default kit. Run `make` again to restore the multiuser pair.

```sh
make check-rootfs65
out/macos-efs/efscat --space out/macos-efs/multi.efs
out/macos-efs/efscat out/macos-efs/multi.efs /etc/inittab
```

`efscat` reads a clean partition image and returns link text without
following symlinks. Run `make check-efs` to test the host formatter or
`make check-rootfs` to check the single-user images. For the standard
system and both SDKs, see [IRIX 6.5 image checks](../dev/README.md#check-an-image).
To change the default filesystem layout, edit [multi.patch](multi.patch)
and the corresponding [staging rules](host.mk).

## Service defaults

Multiuser builds enable all four [`chkconfig` flags](../../docs/services.md).
Use [`CHKCONFIG_OFF`](../../docs/services.md#set-defaults-at-build-time)
for a read-only image. IP63 inherits the settings from the full SDK.

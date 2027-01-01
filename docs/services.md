# IRIX service startup

On multiuser N64 and HexyCore images, run `chkconfig` to list the flags.
All four default to `on`. The [startup scripts](../n64/efs/multi/inittab)
check them at run levels 2 and 3.

| Flag | Effect when off |
| --- | --- |
| `network` | Skip DHCP and `inetd`. Loopback (`lo0`) and local logins still work. |
| `autoconfig_ipaddress` | Skip Proclaim (DHCP). You can still configure the interface manually. |
| `inetd` | Disable incoming Telnet and FTP together. DHCP still works. |
| `syslogd` | Skip system logging. The hostname is still set. |

## Change a flag in IRIX

To keep DHCP and disable incoming logins, run as root on the local console.

```sh
chkconfig inetd off
chkconfig -s
```

Use `chkconfig inetd on` to enable it again. Changes apply at the next
boot. Running services keep their current state. In scripts, IRIX returns
the flag state even after a change (`0` for on, `1` for off). A failed
write returns `2`.

`/var/config` links to `/etc/config` on the root EFS. To save changes,
boot with `rootrw=1` and verify that the root was remounted read-write on
[IP64](../n64/ip64/storage.md#checking-the-root-at-boot) or
[IP63](../hexy/ip63/storage.md#root-filesystem-and-temporary-files).
On a read-only root you can inspect the flags and set defaults at build time.

## Set defaults at build time

To disable services in a new image, pass a space-separated list of flags
in `CHKCONFIG_OFF`. This example keeps DHCP and disables Telnet and FTP
on the standard cartridge image.

```sh
make -j6 CHKCONFIG_OFF=inetd
```

The same option works with `rootfs65`, `sdk-cart-kit65` and `usb-rootfs65`.
[IP63](../hexy/README.md#build-on-linux-and-macos) inherits the flags
from the full SDK. Rebuild the SDK with the desired flags before building
the IP63 multiuser image.

## Check network access

Use an isolated network. Telnet and FTP send credentials in clear text.
Check the [network script](../n64/efs/multi/network) and the DHCP address
on [IP64 `usbn0`](../n64/ip64/network.md#check-the-connection) or
[IP63 `te0`](../hexy/TANG.md#log-in-and-check-the-system). For initial
passwords see [Login](../README.md#login).

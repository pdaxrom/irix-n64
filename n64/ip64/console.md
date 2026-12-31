# IP64 consoles and network access

## Login

The standard and development images start [two gettys](../efs/multi/inittab)
at run level 2. UART carries kernel messages. The TV mirrors UART until
the first open of `tport`, then each terminal has its own login.

| Terminal | Input | Screen |
| --- | --- | --- |
| `/dev/ttyd1` | N64cart UART, 115200 8N1, flow control and local echo off | 80 × 24 |
| `/dev/tport` | Randnet-compatible keyboard or USB keyboard in host mode | 40 × 26 at 320×240, 80 × 56 at 640×480 |

Use `user` for normal work and `root` for administration. The first build
creates `out/macos-efs/accounts/passwords` on the build host. Rebuilds reuse it
while the accounts directory exists. Emulator tests use separate accounts.

On a [writable root](romfs.md#checking-the-root-at-boot), run `passwd` locally
to change your password or `passwd user` as root. The change stays on that
EFS. The host file still lists the initial passwords. IRIX 6.2 uses the first
eight characters.

The [login profile](../efs/multi/profile) sets Ctrl+C for interrupt.
Use `stty intr '^C' erase '^?'` to make DEL act as Backspace.
For maintenance without gettys, set [initstate=s](bootenv.md#options).

Randnet and usb2n64 use the same US key positions as N64cart-manager.
Home, End and the arrow keys send terminal escape sequences. Use Ctrl+Up
and Ctrl+Down for Page Up and Page Down. F1 through F12 send VT-style
sequences. Left Alt and the GUI key alone produce no text.

## Service startup

On multiuser N64 and HexyCore images, run `chkconfig` to list the flags.
All four default to `on`. The [startup scripts](../efs/multi/inittab)
check them at run levels 2 and 3.

| Flag | Effect when off |
| --- | --- |
| `network` | Skip DHCP and `inetd`. Loopback and local logins still work. |
| `autoconfig_ipaddress` | Skip Proclaim (DHCP). You can still configure the interface manually. |
| `inetd` | Disable incoming Telnet and FTP together. DHCP still works. |
| `syslogd` | Skip system logging. The hostname is still set. |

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
boot with [`rootrw=1`](romfs.md#checking-the-root-at-boot) and check that
the root was remounted read-write. On a read-only root you can inspect
the flags or [set defaults at build time](../efs/README.md#service-defaults).

## Networking

Use an isolated link. Telnet and FTP transmit credentials in clear text.
Both USB modes use `usbn0`.

* In `device` mode connect the cartridge to a computer providing DHCP,
  for example via macOS Internet Sharing on the N64cart CDC ECM interface.
* In [host mode](bootenv.md#usb-mode) connect an RTL8150 or CDC ECM adapter
  before boot. The [driver](usbnet.c) does not support RNDIS or NCM.

With `network` and `autoconfig_ipaddress` on,
[netstart](../efs/netstart) reads [netif.options](../efs/netif.options)
and starts Proclaim if the interface exists. Check the address, lease,
name servers, routing table and clock from IRIX.

```sh
/usr/etc/ifconfig usbn0
cat /var/adm/proclaim.lease_info_ascii.usbn0
cat /etc/resolv.conf
netstat -rn
date
grep ntpdate /var/adm/SYSLOG
```

[inetd](../efs/multi/network) starts Telnet and FTP on demand.
Connect to the `inet` address as `user`. FTP rejects root. Use binary
mode for ROMs and executables. Upload to `/var/tmp` with a read-only root,
or `/usr/people/user` on a writable root. Check `df -k /var` and
`df -i /var` before transferring files.

To stop accepting new connections for this boot, run
`/sbin/sh /etc/init.d/network stop` as root on a local console.

## Input and diagnostics

* `n64input list` probes Joybus ports 0–3. Try `n64input joypad 0`,
  `n64input mouse 1` or `n64input kbd 3` for the corresponding port.
* For USB, use `lsusb -t` and `hinv -t hid`. Query a device with
  `n64input ukbd 0`, `n64input umouse 0` or `n64input ugamepad 0`.
  Unit numbers are independent for each class. Raw keyboard reads require
  root. Num Lock and Scroll Lock control the keyboard LEDs only.
* In the 6.5 SDK, read [struct ip64_hid_state](include/sys/ip64hid.h)
  from the device shown by `hinv`. Reading mouse state consumes the
  accumulated motion for all readers.
* Run `hinv -v` for inventory, `ps -ef` for processes and `top -I -s 2`
  to watch a build. Logs under `/var/adm` disappear on reboot.

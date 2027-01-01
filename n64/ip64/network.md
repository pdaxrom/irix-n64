# IP64 Ethernet and network access

Use an isolated link. Telnet and FTP transmit credentials in clear text.
Both USB modes use `usbn0`.

## Connect to a computer

Use [`usbmode=device`](usb.md#choose-a-role), the default. Connect the
cartridge before launch to a computer providing DHCP, for example via
macOS Internet Sharing on the N64cart CDC ECM interface.

## Use an Ethernet adapter

Follow the [host wiring instructions](usb.md#connect-peripherals) and set
`usbmode=host`. Connect one full-speed RTL8150 or CDC ECM adapter before
boot. The [driver](usbnet.c) does not support RNDIS or NCM. For a USB
root, use a powered hub for the drive and adapter.

## Check the connection

With the [`network` and `autoconfig_ipaddress` flags](../../docs/services.md) on,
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

## Telnet and FTP

[inetd](../efs/multi/network) starts Telnet and FTP on demand.
Connect to the `inet` address as `user`. FTP rejects root. Use binary
mode for ROMs and executables. Upload to `/var/tmp` with a read-only root,
or `/usr/people/user` on a writable root. Check `df -k /var` and
`df -i /var` before transferring files.

To stop accepting new connections for this boot, run
`/sbin/sh /etc/init.d/network stop` as root on a local console.

To disable incoming logins across reboots,
[change the `inetd` flag](../../docs/services.md#change-a-flag-in-irix).
Use a [local console](console.md#login) for administration. The
[ares network tests](../ares/README.md#usb) cover both USB roles.

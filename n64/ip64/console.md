# IP64 consoles and login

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

On a [writable root](storage.md#checking-the-root-at-boot), run `passwd` locally
to change your password or `passwd user` as root. The change stays on that
EFS. The host file still lists the initial passwords. The traditional IRIX password hash
uses the first eight characters.

The [login profile](../efs/multi/profile) sets Ctrl+C for interrupt.
Use `stty intr '^C' erase '^?'` to make DEL act as Backspace.
For maintenance without gettys, set [initstate=s](bootenv.md#options).

## Input and diagnostics

See [Joybus and USB HID](input.md) for key mappings, mouse and gamepad
queries and the application interface. For USB input, follow the
[host wiring instructions](usb.md#connect-peripherals) before boot.

Run `hinv -v` for inventory, `ps -ef` for processes and `top -I -s 2`
to watch a build. Logs under `/var/adm` disappear on reboot.

## Networking

For remote login and file transfer see [IP64 Ethernet](network.md).
If login works locally but the network is down, check
[`usbn0` and the DHCP lease](network.md#check-the-connection).

## Service startup

Check the [service flags](../../docs/services.md) with `chkconfig` on a
local console before changing DHCP, Telnet, FTP or system logging.

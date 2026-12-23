# N64cart boot environment v1

Use the 1 Mbit SRAM save mode (131072 bytes) for an IP64 ROM. Reserve
bytes 0 through 511 for the structure in [bootenv.h](bootenv.h).
The kernel reads PI address `0x08000000` (KSEG1 `0xa8000000`) once before
starting USB. It never writes SRAM. Leave the other 130560 bytes alone.

| Offset | Bytes | N64 memory order |
| --- | --- | --- |
| 0 | 8 | ASCII `IP64ENV1` |
| 8 | 4 | Big-endian payload length, including both final zero bytes |
| 12 | 4 | Big-endian CRC-32/ISO-HDLC of the payload alone |
| 16 | 496 | Printable ASCII `name=value` records, each terminated by zero, followed by one extra zero. Zero-fill unused bytes. |

The manager should populate the record only for IP64, after loading the
save and applying `swap_save_buffer()`, before `calc_md5()` and the existing
word writes in `rom_loader.c`. The normal 128 KiB .sra disk representation
reverses each group of four bytes. An in-memory override should be applied
on each launch. Clear the header when explicitly disabling an override
that might already exist in the save.

Use lowercase `kernname=/unix`. This is the path of the matching IRIX ELF
inside the guest. The ROM filename and the ROMFS root image are separate.
The IRIX runtime loader needs a matching symbol table to load modules.
Setting the variable alone does not supply that file. Version 1 accepts
one `kernname` (also spelled `Kernname`) starting with `/unix` and at most
99 characters in the value. The standard and development images supply the matching
`/unix`. Omit `kernname` for the 4 MiB single-user images.

The manager can pass the following independent settings through the same
record. The kernel calls IRIX `getargs()` before reserving the framebuffer
and looking up the selected EFS image.

| Key | Accepted values | Default and fallback |
| --- | --- | --- |
| `videotiming` | `320x240` progressive or `640x480` interlaced | `320x240` |
| `videodepth` | `16` for RGBA5551 or `32` for RGBA8888 | `16` |
| `root` | `romfs://` followed by the image path, up to 255 bytes including the prefix | `romfs://irix.efs` |
| `rootrw` | `0` for read-only EFS or `1` to request writes inside the EFS image | `0` |
| `initstate` | `s` for single-user or `2` for multiuser | The image's `initdefault`, normally `2` |

Omit either storage key to use its default. The first path component
follows the second slash directly. An alternate image can live in a
subdirectory, for example `root=romfs://dev/sdk.efs`. A valid selection
that cannot be opened stops boot. See [ROMFS and EFS](romfs.md) before
enabling writes.

Unknown keys are ignored. Unsupported display values fall back individually.
Duplicate supported keys, bad framing, a failed CRC, an invalid root prefix
or size, or a rootrw value other than 0 or 1 discard the entire record. See [display geometry and RAM use](console.md#video-modes).

## Boot mode

The stock IRIX `init` reads `initstate` through `sgikopt` before using
[`/etc/inittab`](../efs/multi/inittab). The standard, IDO and SDK images
all default to level 2. Change the SRAM setting before starting the ROM.
Both modes use the same EFS file and the same root password from
`out/macos-efs/accounts/passwords`.

* Omit `initstate` or set `initstate=2` for normal services and independent
  [TV and UART logins](console.md).
* Set `initstate=s` for maintenance. Enter the root password on UART at
  the single-user prompt. The TV mirrors the console. No getty, DHCP
  client or Telnet server starts.

For example, boot the SDK image in single-user mode with these records.

```text
root=romfs://irix-sdk.efs
initstate=s
```

An unsupported level is ignored without losing the selected root.
A duplicate `initstate` invalidates the entire record. Omit this key on
the minimal 4 MiB test images, which have no multiuser login programs.

## Record examples

For example, a manager can build the high-resolution 32-bit record from
this C array. Its implicit final NUL terminates the list.

```c
static const unsigned char payload[] =
    "kernname=/unix\0videotiming=640x480\0videodepth=32\0";
```

Copy all `sizeof(payload)` bytes. The length is 50 (`00 00 00 32`) and
the CRC is `bb e2 83 fc`. The kernel prints each accepted record and
the effective mode, such as `IP64 VI 640x480i RGBA32`, on UART.

The following complete test record uses a 16-byte payload. Append 480 zero
bytes. The CRC uses reflected polynomial `0xedb88320` and initial and final
XOR `0xffffffff`.

```text
49 50 36 34 45 4e 56 31 00 00 00 10 25 44 d1 22
6b 65 72 6e 6e 61 6d 65 3d 2f 75 6e 69 78 00 00
```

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
99 characters in the value. `make multi-cart-kit` supplies the matching
`/unix`. Omit `kernname` for the 4 MiB single-user images.

The manager can offer two independent selectors. Omit either key to use
its default. The kernel passes the values through IRIX `getargs()` and
reserves the framebuffer before starting VM.

| Key | Accepted values | Default and fallback |
| --- | --- | --- |
| `videotiming` | `320x240` progressive or `640x480` interlaced | `320x240` |
| `videodepth` | `16` for RGBA5551 or `32` for RGBA8888 | `16` |

An unrecognized value falls back for that key only. Unknown keys are
ignored. Duplicate supported keys, bad framing or a failed CRC discard
the entire record. See [display geometry and RAM use](console.md#video-modes).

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

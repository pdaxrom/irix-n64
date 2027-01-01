# Build the IP64 kernel on Linux and macOS

## Inputs

Prepare the [host packages, original sources and toolchain](../../docs/building.md).
Check the [N64cart dependencies](../../docs/building.md#n64cart-and-rom-tools)
and [IDO setup](../../docs/building.md#ido-and-headers) before building.
For the other board, use the [IP63 targets](../../hexy/README.md#kernel-development).

## IP64 build targets

Run from the repository root. These targets stay local even with `INDY` set.

| Command | Result with default settings |
| --- | --- |
| `make stage` | Patched sources in `out/ido-65/irix/kern/` |
| `make master` | [lboot](../lboot/README.md) configuration in `out/ido-65/sysgen/` |
| `make board` | `out/ido-65/out/unix.n64` with symbols and `out/ido-65/kernel.map` |
| `make measure` | ELF headers and section sizes |
| `make audit` | Required symbols and the TLB restore sequence in `resume` |
| `make -j6 rom` | Audited kernel, `out/irix-ido65.z64` and matching GDB file `out/irix-ido65.elf` |
| `make dev-rom` | Multiuser kernel in `out/irix-dev65.unix`, with `out/irix-dev65.z64` and `out/irix-dev65.elf` |
| `make` | [Cartridge kit](../README.md#build) with the multiuser ROM, 16 MiB EFS and checksums |

Use `irix-ido65.z64` for the [minimal test images](../../docs/images.md#test-images).
Its default `/var` limit is 128 KiB. The standard system and SDK images
use `irix-dev65.z64` with a [larger compressed RAM disk and swap](../dev/README.md#space-and-memory).

Use `make diag-rom DIAG_NAME=my-build` to save a ROM and ELF together
under a separate name in `out/`. Compiler logs are in `out/ido-65/logs/`.
When replacing `orig/`, move the corresponding staged build tree aside
so Make copies the new sources.

## Changing the port

The [build rules](Makefile) apply [compatibility fixes](../common/compat.patch),
the [page coloring fix shared by IP63 and IP64](../common/chunk-color.patch),
the [platform](../ip64/platform.patch) and [board](../ip64/board.patch) patches,
then [IDO assembly fixes](asm.patch) to a private copy. Run `make check-patches`
to check the shared patches and staged driver inputs.

For a new kernel module, update [sources](sources) and its
[archive assignment](../lboot/modules.mk). Board-specific files are listed
in the [Makefile](Makefile). The [linker script](ip64.ld) places `n64_start`
at `0x80004000`. IP64 uses MIPS II C and MIPS III assembly.

# Build the kernel on Linux and macOS

## Inputs

**Ubuntu 24.04+** (x86-64). Install the host tools for both ports.

```sh
sudo apt install build-essential git curl pkg-config libelf-dev libcrypt-dev \
    flex bison byacc ed m4 perl python3 xz-utils bzip2 binutils-source
```

For QEMU tests add `qemu-system-mips gdb-multiarch gdb`. For a Kit 5.2 ISO
add `genisoimage` or supply [KIT_ARCHIVE](../dev/USB.md#inputs).

**macOS** (Apple Silicon). Install Xcode Command Line Tools and run
`brew install make pkgconf libelf byacc python`. For QEMU tests add
`qemu` and `coreutils` and install `mips64-elf-gdb` with your cross-toolchain.

**Both hosts**. Place the original sources in `orig/irix/` and `orig/eoe/`.
Install the big-endian `mips64-elf-gcc` toolchain with matching binutils.
Override any of these paths with environment variables.

| Variable | Default |
| --- | --- |
| `N64_INST` | Linux `~/.local/n64_inst`, macOS `~/Library/n64-toolchain` |
| `LIBDRAGON` | `~/Work/N64/libdragon` (pdaxrom/libdragon, branch `n64cart_support`) |
| `N64CART` | `~/Work/N64/N64cart` (pdaxrom/N64cart) |
| `PMAX` | `../pmax` for [IP63](../../hexy/README.md) |

IP64 includes the [driver and disk utility sources](../vendor/rebsd/).
For N64cart ROMFS and the ROM tools, clone these dependencies once.

```sh
git clone --branch n64cart_support https://github.com/pdaxrom/libdragon.git ~/Work/N64/libdragon
git clone https://github.com/pdaxrom/N64cart.git ~/Work/N64/N64cart
```

If the installed SDK lacks `font.h` or its ROM rules predate Expansion Pak
support, the build uses the libdragon checkout and builds the ROM tools under `out/`.

Run `make ido-setup` to fetch and build IDO 7.1 and extract the SGI headers,
or let the kernel build do it. [tools.mk](tools.mk) pins the revisions and
checks the header archive. For kernel-only builds, set `IDO_BIN` to reuse
a complete `build/7.1/out`. The [6.5 userland](../dev/README.md#irix-65)
also requires the IDO source and object files.
The kernel defaults to 6.2 SDK headers. `IDO_HEADERS=65` selects the 6.5 set.

## IP64 build targets

Run from the repository root. These targets stay local even with `INDY` set.

| Command | Result with default settings |
| --- | --- |
| `make stage` | Patched sources in `out/ido-62/irix/kern/` |
| `make master` | [lboot](../lboot/README.md) configuration in `out/ido-62/sysgen/` |
| `make board` | `out/ido-62/out/unix.n64` with symbols and `out/ido-62/kernel.map` |
| `make measure` | ELF headers and section sizes |
| `make audit` | Required symbols and the TLB restore sequence in `resume` |
| `make -j6 rom` | Audited kernel, `out/irix-ido62.z64` and matching GDB file `out/irix-ido62.elf` |
| `make` | ROM plus the [multiuser EFS](../efs/README.md) and checksums |

Use `make diag-rom DIAG_NAME=my-build` to save a ROM and ELF together
under a separate name in `out/`. Compiler logs are in `out/ido-62/logs/`.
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

# Build host setup

Run Make from the [repository root](../README.md) on Linux or macOS.
Use a separate `out/` per host because it contains native executables.
Both hosts use the same output paths, including `out/macos-efs/`.
Keep the SGI files and generated images private.

## Host packages

**Ubuntu 24.04+** (x86-64). Install the host tools for both ports.

```sh
sudo apt install build-essential git curl pkg-config libelf-dev libcrypt-dev \
    flex bison byacc ed m4 perl python3 xz-utils bzip2 binutils-source
```

For QEMU tests add `qemu-system-mips gdb-multiarch gdb`. For a Kit 5.2 ISO
add `genisoimage` or supply [KIT_ARCHIVE](full-sdk.md#inputs).

**macOS** (Apple Silicon). Install Xcode Command Line Tools and run
`brew install make pkgconf libelf byacc python`. For QEMU tests add
`qemu` and `coreutils` and install `mips64-elf-gdb` with your cross-toolchain.

## Sources and toolchain

Place the original sources in `orig/irix/` and `orig/eoe/`.
Install the big-endian `mips64-elf-gcc` toolchain with matching binutils.
Override any of these paths with environment variables.

| Variable | Default |
| --- | --- |
| `N64_INST` | Linux `~/.local/n64_inst`, macOS `~/Library/n64-toolchain` |
| `LIBDRAGON` | `~/Work/N64/libdragon` (pdaxrom/libdragon, branch `n64cart_support`) |
| `N64CART` | `~/Work/N64/N64cart` (pdaxrom/N64cart) |
| `PMAX` | `../pmax` for [IP63](../hexy/README.md) |

## N64cart and ROM tools

IP64 includes the [driver and disk utility sources](../n64/vendor/rebsd/).
For N64cart ROMFS and the ROM tools, clone these dependencies once.

```sh
git clone --branch n64cart_support https://github.com/pdaxrom/libdragon.git ~/Work/N64/libdragon
git clone https://github.com/pdaxrom/N64cart.git ~/Work/N64/N64cart
```

If the installed SDK lacks `font.h` or its ROM rules predate Expansion Pak
support, the build uses the libdragon checkout and builds the ROM tools under `out/`.

## IDO and headers

Run `make ido-setup` to fetch and build IDO 7.1 and extract the SGI headers,
or let the kernel build do it. [tools.mk](../n64/ido/tools.mk) pins the revisions and
checks the header archive. For kernel-only builds, set `IDO_BIN` to reuse
a complete `build/7.1/out`. The [6.5 userland](../n64/dev/README.md#irix-65)
also requires the IDO source and object files.
The kernel and user programs both use the pinned IRIX 6.5 headers.
For the system linker, install `binutils-source` on Ubuntu or set
`BINUTILS_ARCHIVE` or `IRIX_LD` as described in the [userland setup](../n64/dev/README.md#irix-65).
Use a real directory for `orig/` when running `make check-patches`.
Git rejects paths through a symbolic link in this check.

## Next steps

* For [IP64](../n64/README.md#build), choose the [image and installation media](images.md#ip64).
  Only the SDK images require installer media.
* For [IP63](../hexy/README.md#build-on-linux-and-macos), use Python 3.11
  or later and the HexyCore sources. For the multiuser image, also prepare
  the N64 ROM tools and [full SDK inputs](full-sdk.md#inputs).
* For kernel work, see the [IP64 build targets](../n64/ido/README.md#ip64-build-targets)
  or [IP63 kernel targets](../hexy/README.md#kernel-development).
* Before removing build outputs, read the [clean build warning](../README.md#clean-build).

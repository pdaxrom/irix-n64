# Build the kernel on macOS

## Inputs

* Use Apple Silicon macOS with Xcode Command Line Tools, Git, curl,
  flex, bison, GNU Make, pkg-config and libelf. With Homebrew, run
  `brew install make pkgconf libelf`. The IDO build calls `gmake`.
* Place the original IRIX 6.5.7m sources under `orig/` with `irix/` and
  `eoe/` directly below it. Leave this tree unchanged.
* Install the big-endian MIPS cross-toolchain under `N64_INST`. Check for
  `bin/mips64-elf-gcc` and the matching binutils. IP64 also needs `pdaxrom/libdragon`
  (`include/n64.mk` and `mips64-elf/include/font.h`).
* IP64 uses `pdaxrom/rebsd` for N64 input, USB, disk and RAM compression
  drivers and `pdaxrom/N64cart` for `fw/romfs`. Use complete checkouts.
  [IP63](../../hexy/README.md) uses PMAX for board support.

The path defaults below can be overridden in your shell.

```sh
export N64_INST="$HOME/Library/n64-toolchain"
export REBSD="$HOME/Work/N64/retrobsd"
export N64CART="$HOME/Work/N64/N64cart"
```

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

The [build rules](Makefile) apply [common fixes](../common/compat.patch),
the [platform](../ip64/platform.patch) and [board](../ip64/board.patch) patches,
then [IDO assembly fixes](asm.patch) to a private copy. Run `make check-patches`
to check the shared patches and staged driver inputs.

For a new kernel module, update [sources](sources) and its
[archive assignment](../lboot/modules.mk). Board-specific files are listed
in the [Makefile](Makefile). The [linker script](ip64.ld) places `n64_start`
at `0x80004000`. IP64 uses MIPS II C and MIPS III assembly.

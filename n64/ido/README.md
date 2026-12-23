# Local IP64 kernel build with IDO

This build runs on Apple Silicon macOS. It uses the C and assembler passes from [ido-static-recomp](https://github.com/decompals/ido-static-recomp/tree/e413af17ebc40fae540b80e3fbdb89e41bbc66f0) and the original SGI headers in [pdaxrom/irix-gcc](https://github.com/pdaxrom/irix-gcc/tree/2aa3421b4b4b9f8962cdd864243d82d7a458fcff/files). The native [IRIX build](../README.md#native-irix-build) uses the original MIPSpro flags, smake rules and lboot inputs.

## Inputs

* Keep the IRIX 6.5.7m sources in `orig/`. The source copy, compiler output and SGI headers stay in ignored directories.
* Install the [usual N64 tools](../README.md#build) and GNU Make (`gmake` on macOS). Keep the ReBSD and N64cart checkouts in the usual locations or set `REBSD` and `N64CART`.
* The [macOS port of lboot](../lboot/README.md) uses the host C compiler, flex, bison, pkg-config and libelf. On the tested Mac, Xcode supplies the compiler, flex and bison. Install the remaining host dependencies with `brew install make pkgconf libelf`.

A fresh build generates its own IP64 configuration. It requires no SSH connection, Indy-generated source, prebuilt kernel or EFS image. The default `make` also needs [installed IRIX files](../efs/README.md#prepare-the-input-files-once) for the multiuser root filesystem, including the network utilities.

## Build and test

Run from the repository root. The first invocation fetches the pinned compiler and a Git LFS archive, verifies the archive against its SHA-256 and extracts only `usr/include`. To prepare those dependencies separately, run `make ido-setup`. To use an existing complete IDO 7.1 build, pass `IDO_BIN=/path/to/build/7.1/out`.

Each local step builds its own prerequisites. The names below work with `INDY` set or unset.

| Local command | Output with the default header set | Native IRIX command |
|---|---|---|
| `make stage` or `make upload` | Private patched kernel tree under `out/ido-62/irix/kern` | `make native-upload` |
| `make master` or `make ido-master` | `out/ido-62/sysgen/master.c` and `modules` | `make native-master` fetches the Indy reference |
| `make board` | Linked kernel `out/ido-62/out/unix.n64` | `make native-board` |
| `make fetch` | Full ELF copy `out/irix-ido62.unix`, named with `IDO_IMAGE` | `make native-fetch` |
| `make ip20` | [IP20 size baseline](../native/README.md) in `out/ip20-62/out/` | `make native-ip20` |

The local `upload` and `fetch` targets operate entirely on disk. The native variants require an SSH destination. `make package` and `make native-package` create the same private `out/indy.tgz` archive locally.

The commands `make`, `make macos` and `make cart-kit` all build the kernel, ROM and [multiuser EFS](../ip64/console.md). Use `make ido-cart-kit` for the minimal test image. The verified cartridge files are in `out/macos-efs/n64cart/`. Run `make n64` to skip the filesystem. It shares the local build with `make rom`, `make ido` and `make ido-n64`. For the [IRIX toolchain](../README.md#native-irix-build), use `make native-n64 INDY=user@indy` for the kernel and ROM or `make native INDY=user@indy` for the complete kit.

```sh
make
make -j6 check-lboot
make -j6 test
make ares-test
make ares-io
make ares-net
```

`make measure` links the kernel and reports its ELF headers and sizes. `make audit` checks the symbols and the TLB restore sequence in `resume`. Both targets stop before ROM packaging and require no EFS inputs.

The default output pair is `out/irix-ido62.z64` and `out/irix-ido62.elf`. The suffix selects the header set. Both builds target the same IRIX 6.5.7m o32 kernel. Set `IDO_IMAGE=irix-p20` to name the exported pair. The native files `out/unix.n64`, `out/irix.z64` and `out/diag.elf` remain separate. The local build uses the same `CART_POLL` and `CART_USB` options as the Indy.

Use `make diag-rom` to keep a second copy of the same ROM and its matching ELF. The basename defaults to `$(IDO_IMAGE)-diag`, for example `out/irix-ido62-diag.z64` and `out/irix-ido62-diag.elf`. Set `DIAG_NAME=irix-local` to save the pair as `out/irix-local.z64` and `out/irix-local.elf`.

| Selection | Header directory | Kernel and link map |
|---|---|---|
| `make -j6 rom` | `out/irix-gcc/62/usr/include` | `out/ido-62/out/unix.n64`, `out/ido-62/kernel.map` |
| `make -j6 rom IDO_HEADERS=65` | `out/irix-gcc/65/usr/include` | `out/ido-65/out/unix.n64`, `out/ido-65/kernel.map` |

The default 6.2 headers match the Indy host release. The kernel's own headers and staged 6.5.7m headers take priority over the SDK. The SDK supplies compiler headers including `stdarg.h`, `values.h`, `inttypes.h`, ELF and ECOFF definitions. Both SDKs produced identical machine code and all 248 assembly definitions in the P20 comparison. Source path strings and build timestamps can differ.

`make check-lboot` runs without disk fixtures. The nine default QEMU cases use `out/macos-efs/probe.efs` and `out/macos-efs/irix.efs`. `make test-efs` runs case 5 using only the probe. `make test-user` runs cases 6, 7 and 8 with the minimal root. With `CART_POLL=1` it skips the IRQ case 7.

The [ares suites](../ares/README.md) require the local ares checkout. The network suite uses `out/macos-efs/net.efs`. The ROM and `irix.efs` stay separate. No test writes a physical cartridge.

## How the local build differs

The [source list](sources) records the common translation units used in P18, in link order. The [Makefile](Makefile) adds the board files and builds 384 C and 48 assembly objects for the default kernel. The four implementation files included by `io/sem.c` compile through that file once. The [module rules](../lboot/modules.mk) also build 20 stub objects for configuration and fallback archives. The host lboot generates `sysgen/master.c` and `sysgen/modules` in each header set’s build directory. When adding a module, update the source list and its archive assignment.

The local build applies [asm.patch](asm.patch) to its own working tree after the shared IP64 patches. IDO's ANSI preprocessor needs explicit token pasting for FPU register names and an empty replacement for the disabled SPL check. The Indy uses its original assembler path. The target compiler emits the structure offsets from `ml/genassym.c`. A [small host program](assym.c) reads the relocated big-endian table, so no IRIX executable runs on macOS.

The [linker script](ip64.ld) places `n64_start` at `0x80004000` and puts code, data and zero-fill in one load segment. The local build checks ELF class, byte order, machine and IDO flags before allowing GNU ld to combine MIPS II C and MIPS III assembly in the same o32 image. The regular symbol and TLB audit runs before the [libdragon recipe](../Makefile). Each compiler log is in `out/ido-62/logs/` or `out/ido-65/logs/`.

Treat `orig/` as immutable. After replacing the original tree, move the corresponding `out/ido-62` or `out/ido-65` working directory aside before rebuilding. A new local build will stage the replacement sources.

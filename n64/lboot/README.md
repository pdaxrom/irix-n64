# Building the IP64 configuration on macOS

`make -j6 ido` now builds the kernel and ROM from a clean checkout with the original IRIX source tree, the [local toolchain and board inputs](../ido/README.md). The Mac compiles the offline parts of `orig/irix/cmd/lboot` and runs them on the host. The native [Indy build](../README.md#native-irix-build) continues to use MIPSpro, smake and its own IRIX lboot.

## Commands

Use a Mac with Xcode command line tools, flex, bison, pkg-config and libelf. On the Apple Silicon development host, `brew install make pkgconf libelf` supplies GNU Make and the ELF library with its pkg-config metadata.

| Command at the repository root | Result |
|---|---|
| `make lboot` | Build only the host tool in `out/ido-62/lboot/lboot`. |
| `make -j6 master` or `make -j6 ido-master` | Generate `out/ido-62/sysgen/master.c` and the ordered module list without linking the final kernel. |
| `make -j6 compare-lboot` | Check the default tables and module order against the recorded IP64 checksums. |
| `make -j6 ido` | Generate the configuration, compile and audit the kernel, then export the ELF and libdragon ROM. |
| `make -j6 check-lboot` | Test driver discovery, tagged tuning, missing modules and unsupported hardware probes. |
| `make -j6 ido IDO_HEADERS=65` | Use the 6.5 SDK in a separate `out/ido-65` tree. |

These commands use no Indy output. The [macOS EFS tools](../efs/README.md) build the userspace fixture from local IRIX files. See the [local build notes](../ido/README.md) for QEMU and ares.

## Configuration inputs

The default inputs are [system](../ip64/system), [cartuart](../ip64/cartuart), [romdisk](../ip64/romdisk), and the original kernel's `master.d`, `mtune` and `mtune/stune`. Use `SYSTEM`, `MASTER_D`, `MTUNE` or `STUNE` to point at private copies. Paths are relative to the repository root or absolute. The input directories and `orig/` stay read-only.

For example, after the first build, test a 32-bit tunable and restore the default configuration.

```sh
printf 'ngroups_max,32 = 25\n' > out/test.stune
make -j6 ido STUNE=out/test.stune IDO_IMAGE=irix-tuned
grep '^int.*ngroups_max =' out/ido-62/sysgen/master.c
make -j6 ido
```

The generated value is `0x19` in the test and `0x10` with the stock configuration. Switching paths causes regeneration even if the original file is older.

## Build details

1. [host.mk](host.mk) copies the IRIX lboot sources to a private directory. It applies the shared [offline patch](../common/lboot.patch), followed by the [Darwin patch](darwin.patch) only in that copy. Flex and bison generate the scanner and parser. The host uses unsigned plain characters and explicit big-endian header reads for MIPS o32.
2. [modules.mk](modules.mk) groups the local IDO objects according to the [native targets](../ip64/targets). Each configuration run builds a fresh boot directory with individual drivers, archives and the `pts.a` and `socket.a` aliases. A temporary relocatable `kernel.o` lets lboot inspect the board symbols. Its [link script](kernel.ld) discards IDO GP statistics that GNU ld cannot merge during a relocatable link.
3. IRIX lboot parses the configuration, resolves dependencies, reads the ELF symbol tables with libelf, and emits the device switches, startup tables, tunables and administration tables. The same [empty EDT patch](../ip64/empty-edt.patch) as on the Indy keeps the equipment count at zero. The results are `sysgen/master.c` and the ordered, potentially repeated module list in `sysgen/modules`.
4. The local [IDO Makefile](../ido/Makefile) compiles the generated source and links the selected module members in the established IP64 object order. It offers additional stub objects to GNU ld only when the corresponding implementation is absent. This prevents the EFS stub's initialized `efs_fstype` from overriding the real filesystem's COMMON symbol.

The host tool supports static builds with `-l` and `NOPROBE: 1`. It rejects live module operations, autoconfiguration and hardware probes. IP64 rejects all `VECTOR` lines. The separate [IP20 build](ip20.patch) accepts only the fixed WD93 entry in [ip20.system](../ido/ip20.system) and emits its equipment table without probing the bus. The Mac build supplies the compiler and linker options through Make. The IRIX `CC` and `LD` directives are never executed on macOS. Extend the [source list](../ido/sources) and archive assignments when adding new implementation files.

## Optional comparison with IRIX

The first checksum covers nonblank lines of `master.c` with the native tool invocation comments removed. The second covers the ordered module list. `make check-ip20` uses the original IRIX [IP20 checksums](IP20.sha256). The [IP64 baseline](IP64.sha256) for `make compare-lboot` was updated on macOS for Joybus. The module list adds `joy.o` before `cartuart.o` and the generated driver tables include `ipjb` at major 66. A native comparison requires an IP64 reference built with this configuration.

Use `make native-compare-lboot` for a direct comparison with an existing private `out/native/master.ip64.c`. To refresh that file when the Indy is available, use `native-master` (also called `native-ido-master`) after the native build.

```sh
make native-n64 INDY=user@indy
make native-master INDY=user@indy
make native-compare-lboot
```

The [comparison](tests.mk) checks the exact module order, including repeated archives. `make compare-lboot REFERENCE=/path/to/master.c` also selects a direct comparison with that file. The native IP64 reference must include the empty EDT fix.

For P20, all 390 tunables and the complete 117-entry module list matched the saved IRIX configuration. The kernel's `.text` matched P19, which used the Indy-generated source. Build timestamps and embedded paths can change other sections.

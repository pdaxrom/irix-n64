# Building the IRIX 6.5.7m o32 IP20 size baseline

## Build on macOS

Run `make -j6 ip20` with the [local IDO toolchain](../ido/README.md#inputs) and the original sources in `orig/`. The build uses its own tree in `out/ip20-62/`. It requires no N64cart, ReBSD checkout, root filesystem or SSH connection. Select `IDO_HEADERS=65` to use `out/ip20-65/`.

The [IP20 configuration](../ido/ip20.system) selects the WD93 SCSI controller and the serial console. The IP20 build of [offline lboot](../lboot/ip20.patch) records the fixed controller at 0xbfb00000 without probing hardware. The common [IDO rules](../ido/Makefile) build the IP20 drivers, timer and parity handlers in place of the IP64 board sources. The result is an SGI kernel for size comparisons. It has not been booted on IP20 hardware.

| Output under `out/ip20-62/` | Contents |
|---|---|
| `out/unix.min` | Linked big-endian o32 ELF with symbols |
| `out/unix.stripped` | Stripped ELF |
| `sysgen/master.c`, `sysgen/modules` | Generated configuration and ordered linker inputs |
| `kernel.map`, `out/symbols` | Link map and global symbols |

`make check-ip20` also compares the generated tables and module list with the [recorded checksums](../lboot/IP20.sha256) from the native build. Both header sets produced a single load segment at `0x88004000` with `0x1db3e0` file bytes and `0x203ac0` bytes in memory. The native MIPSpro measurements below are specific to the IRIX linker and compiler.

## Native IRIX build

The build host runs IRIX 6.2 and MIPSpro 7.30 on an IP22. The target is a single-CPU IP20 with 4 KiB pages, product `4D40_O32`. The resulting static kernel is a size baseline. It has not booted on either the IP22 or an N64. Leave the host /unix in place.

### Reproduce the build on an Indy

1. Put the original 6.5.7m tree under `orig/` on the workstation. The [Makefile](../../Makefile) packages irix/kern, irix/include, irix/cmd/lboot and eoe/include. Keep the resulting private archive outside version control.
2. Use an IRIX account where `~/irix657m-o32` does not yet exist. The tools require Git, bash, smake, MIPSpro with o32 support, lex, yacc, libelf, gzip and the standard IRIX binary tools. Run these commands from the repository root with INDY set to the SSH destination. The `native-upload` target creates the directory. If a baseline already exists, go directly to the [N64 build](../README.md).

```sh
export INDY=user@indy
make native-upload
make native-ip20
ssh "$INDY" 'cat irix657m-o32/unix.min' > out/unix.min
ssh "$INDY" 'cat irix657m-o32/unix.stripped' > out/unix.stripped
ssh "$INDY" 'cd irix657m-o32 && elfdump -o unix.min && elfdump -o unix.stripped'
```

The first successful build ran in stages with individual retries. [build](build) collects those steps for a clean tree. A complete second run from scratch remains unverified. The script refuses an existing boot area. Inspect logs/ on the Indy before retrying. The generated smake plans and object commands are in plans/ and logs/*.cmd. The private ROOT holds headers and the lboot staging area. [host-tools](host-tools) applies [lboot.patch](../common/lboot.patch) and builds an offline lboot with the host ctype header and disables live module operations. No installation or reboot is needed.

[patch-tree](patch-tree) applies [compat.patch](../common/compat.patch) with Git to adjust the working copy for the older assembler, C front end and duplicate checkpoint symbols. [sync_o32.s](../common/sync_o32.s) implements the external __synchronize call with a MIPS sync instruction. The compiler ignores several unsupported pragmas. The linker warns about C built for MIPS II and assembly built for MIPS III. The final ELF uses MIPS III and the o32 ABI.

## Configuration

[targets](targets) selects build products. [link](link) generates system.min for lboot, which writes master.c. The kernel includes EFS, WD93 SCSI with dksc, serial console, PTYs, STREAMS, procfs, hwgfs, IPC, BSD and local sockets. There are no graphics drivers, NIC, XFS or NFS implementations. Some USE lines trigger generation of stock master.d stubs for absent subsystems. The build keeps normal disk boot and swap semantics without MINIROOT.

Omitting BSD leaves references from [kernel initialization](../../orig/irix/kern/os/main.c#L279), sockets and system calls. The optional tserialio timestamp driver failed to compile for IP20 and was left out. The regular console uses sduart. Testing stock userspace requires an EFS installation for this configuration.

## Measured image

| Measurement | Bytes |
|---|---:|
| ELF with symbols | 5,550,752 |
| ELF after strip | 1,958,800 |
| PT_LOAD file data | 1,958,288 |
| Additional zero-filled memory | 161,936 |
| **Entire PT_LOAD** | **2,120,224** |
| RAM through the first free page boundary | 2,138,112 |

The Indy elfdump output shows a single PT_LOAD with alignment 0x4000. The linker received -T 88002000. The actual segment starts at 0x88004000, the entry point is 0x88016cb0 and the end matches _end at 0x88209a20. All 469 archive entries matched the plan. There were no undefined global symbols in the ELF symbol table.

[mlsetup](../../orig/irix/kern/os/startup.c#L543) rounds the end up to a page boundary. Preserving the offsets from 0x88000000 would occupy 522 of 2,048 pages. That leaves at most 1,526 pages or 5.961 MiB before boot allocations. The N64 needs a different link address.

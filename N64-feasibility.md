# Running IRIX 6.5.7m on Nintendo 64

The hardware goal is the stock `/sbin/sulogin` prompt followed by a shell over UART on an N64 with the Expansion Pak. Keep the installed IRIX binaries, libraries, device nodes and startup scripts intact. Load the kernel separately from the cartridge. Store the unmodified EFS partition in `romfs:/irix.efs` on N64cart. A separate writable layer is still needed for normal system startup.

**Hardware result.** The [IP64 kernel](n64/README.md) has booted an 8 MiB N64 to a single-user shell. The cartridge holds a 4 MiB read-only EFS with installed IRIX 6.2 binaries from the Indy. The shell ran `ls`, `uname` and `expr`. The root directory and startup configuration are minimal. A stock installation with writable files, swap and multi-user startup still needs testing. The local `orig` directory contains sources. Links into it require a local copy.

## N64 hardware findings

On N64cart firmware 1.13 the manager left VI timing disabled. The P0-10 kernel reported a wrong uncached text checksum even before its first EFS read. Restoring the original PI header and [starting VI early](n64/README.md#framebuffer-and-rdram-refresh) in P0-11 gave the expected checksum and a working shell. The result is consistent with RDRAM refresh depending on VI timing. The [ares tests](n64/ares/README.md) check VI scanout and the separate EFS cache alias fix. The emulator does not simulate DRAM charge loss.

P12 used UART interrupts, USB and the default 4 KiB STREAMS monitor stack. Its physical log stopped after mounting EFS and before confirming the hwgfs mount. The [updated build](n64/README.md#irix-vm-and-interrupts) retains the stock stack and restores the P0-11 instruction spacing around wired TLB writes. P14 mounted hwgfs and reached PID 1, which died from SIGSEGV on the console. Its log lacks the faulting PC. P15 (polling) and P16 (UART RX interrupts) both reached the single-user shell on hardware with the stock stacks and no startup selector or preliminary lookup of `/etc/init`. Both ran with USB disabled. The console printed `IRIX IRIS 6.5-IP64_O32 03170519 IP64` from `uname -a`. The [cartridge mode comparison](n64/README.md#comparing-cartridge-modes) separates UART RX interrupts from USB. P14 and P15 also differ in code layout, so the successful runs alone do not identify the cause of the SIGSEGV. A separate [fork regression](n64/ares/README.md#stack-page-copies-at-fork) affected shell children in ares.

## An o32 system with an IRIX 5.3 root filesystem

The search of local directories, the Indy and public archives did not turn up a complete 5.3 kernel source tree. The [SGI media catalog](https://jrra.zone/sgi/) lists installation release 812-0336-002 for the Indy R4000/R4400/R4600. The source link for 5.3 with XFS leads to a [CD image](https://archive.org/details/irix53xfs). [IRIX-32](https://www.osnews.com/story/136178/irix-community-proposes-to-reverse-engineer-the-last-32-bit-irix-kernel/) was announced as a reverse engineering project.

For an all-o32 system, first test **the 6.5.7m o32 kernel with an installed 5.3 Indy R4x00 EFS root filesystem**. Cross-release compatibility remains a hypothesis. The n32 ABI also has 32-bit pointers but uses a different register convention. Switching to o32 alone does not guarantee a smaller working set.

* The tree contains [4D40_O32defs](orig/irix/include/make/4D40_O32defs) and [4DACE1_O32defs](orig/irix/include/make/4DACE1_O32defs). Under [kcommondefs](orig/irix/kern/kcommondefs) and [commondefs](orig/eoe/include/makerules/commondefs) they use `COMPILATION_MODEL=32`, C with `-mips2 -o32` and assembly with `-mips3 -32`. Low-level code can still use VR4300 instructions. Both profiles are absent from the default EVERYPRODUCT list. IP20 has passed final linking. IP22 remains untested.
* [sysent.c](orig/irix/kern/os/sysent.c) defines the ABI_IRIX5 table. [pproc_exec.c](orig/irix/kern/os/proc/pproc_exec.c) selects it for n32 too. [EFS](orig/irix/kern/fs/efs/efs_vfsops.c) supports a root mount. The IP20 build links with EFS and the supplied stubs for XFS.
* [exec.c](orig/irix/kern/os/exec.c) handles ELF files and scripts. Inspect init, the loader, the libraries and early programs on a real 5.3 installation. Check device numbers, ioctls, system calls, reads of kernel structures through kmem, legacy disk paths and boot scripts. The init and sysinit details below apply to 6.5.7m and need verification for 5.3. Keep 5.3 kernel modules out of the 6.5.7m kernel.

## Measurements on the SGI Indy

The IP22 build host has an R5000, 192 MiB of RAM, IRIX 6.2 and an XFS root. MIPSpro 7.30, smake, tlink, lboot, elfdump and libelf were checked over SSH. The host lacks `/usr/include/make/4DACE1defs`. The source tree provides product definitions. The reduced 6.5.7m build used a private ROOT with 6.5.7m headers and rules, plus compatibility changes in a working copy.

| Image | Disk bytes | PT_LOAD start | File bytes in segment | RAM including BSS | End | Pages including gap |
|---|---:|---|---:|---:|---|---:|
| Installed 6.2 /unix | 4,179,116 | 0x88002000 | 0x211200 | 2,343,528 | 0x8823e268 | 575 |
| [6.5.7m o32 IP20](n64/native/README.md) | 5,550,752 | 0x88004000 | 0x1de190 | 2,120,224 | 0x88209a20 | 522 |
| [6.5.7m o32 IP64](n64/README.md) | 5,210,524 | 0x80004000 | 0x1b1920 | 1,919,256 | 0x801d8918 | 473 |

Each image has one PT_LOAD segment. The IP20 baseline includes SCSI, serial console, EFS and BSD. IP64 retains EFS and BSD, removes the SGI hardware drivers and includes N64cart support. The static footprint is 200,968 bytes smaller than IP20. The IP64 kernel uses its existing interrupt stack during startup. The low-memory region, kernel, color alignment and wired PDA reserve 475 pages. The framebuffer occupies another 38 pages. Of the 1,535 remaining pages, 1,477 are free at the first checkpoint. Initializing I/O and mounting the test EFS leaves 1,397 pages. Process 0 and the hwgfs mount consume another eight pages in this run. The QEMU shell test finished with 909 free pages in polling mode and 908 with UART IRQs.

On the Indy, `/sbin/init` and `/sbin/sulogin` use o32 MIPS II. The shell `/sbin/sh` uses n32 MIPS III. All three lack PT_INTERP and PT_DYNAMIC. However, `/sbin/swap` requests `/lib32/libc.so.1`, which uses MIPS IV on this machine. A MIPS III variant exists in `/usr/lib32/mips3/`. Start with an R4x00 installation to keep the original files intact. The [6.5.7m libc rules](orig/irix/lib/libc/Makefile) also provide separate variants.

## Porting work

| Area | Starting point | N64 work |
|---|---|---|
| Configuration | [IP64_O32defs](n64/ip64/IP64_O32defs), [configuration](n64/ip64/configure) | IP64 is a project-local uniprocessor board with big-endian o32 and 4 KiB pages. Keep IP20 as an independent size reference. |
| Kernel entry | [entry.s](n64/entry.s), [mlsetup](orig/irix/kern/os/startup.c) | Test the PID 1 path with the target installation. Supply boot arguments and a reset path. |
| CPU and MMU | [sbd.h](orig/irix/kern/sys/sbd.h), [tlb.s](orig/irix/kern/ml/tlb.s), [cacheops.s](orig/irix/kern/ml/cacheops.s), [machdep.c](orig/irix/kern/os/machdep.c) | The VR4300 has 32 TLB pairs. The R4000 profile assumes 48. Check Wired/Random, refill, XTLB with UX, FPU context and FR, the 16 KiB I-cache with 32-byte lines, the 8 KiB D-cache with 16-byte lines and PI DMA coherency. See the [NEC manual](https://n64dev.org/p/U10504EJ7V0UMJ1.pdf). |
| Interrupts and console | [cart.c](n64/ip64/cart.c), [cn.c](orig/irix/kern/io/cn.c) | Count/Compare passed the hardware checkpoint. Check shared CART/IP3 on hardware. Keep MI sources masked until each driver has an interrupt handler. Test the [STREAMS terminal](n64/README.md#serial-terminal) under sustained load on real hardware. The minimal root links the console names to /hw/console and /dev/tty to /hw/tty. A stock installation needs writable device nodes. |
| Disk | [ROMFS reader](n64/ip64/romfs.c), [block strategy](n64/ip64/romdisk.c) | Repeat the physical cartridge test with a full EFS partition. Provide writable storage and separate swap for sysinit. |
| Network | [IRIX Ethernet adapter](n64/ip64/usbn.c) | P17 passed [ARP and ICMP in ares](n64/ares/README.md#usb-network-test) over the ReBSD CDC ECM transport. Verify enumeration and traffic on the physical USB link. |

The build takes the CDC ECM transport from ReBSD sys/mips/n64/n64cart_usbnet.c. ReBSD also provides references for VR4300 errata, clock setup and PI ownership. The IP64 kernel starts at physical 0x4000 and uses the IRIX interrupt stack inside the loaded image until sthread0 takes over.

## Requirements of a stock 6.5.7m root filesystem

* [releasedefs](orig/eoe/include/makerules/releasedefs) specifies 6.5.7m and N32_M3. The [ELF loader](orig/irix/kern/os/elf.c) distinguishes o32 and n32. The [init build](orig/eoe/cmd/init/Makefile) installs `/etc/init` as a hard link to `/sbin/init` and selects the interpreter through ROOTRLDNAME. For n32, [commondefs](orig/eoe/include/makerules/commondefs) specifies `/lib32/libc.so.1`. Check PT_INTERP, DT_NEEDED and the ISA of the actual files, including `/sbin/sh`, `/sbin/sulogin` and sysinit commands. A mandatory ELF64 or MIPS IV executable in that chain blocks this configuration.
* `console=d initstate=s` requests a serial console and single-user mode. Runlevel selection in [initialize()](orig/eoe/cmd/init/init.c) still runs sysinit. [inittab](orig/eoe/cmd/initpkg/inittab) runs [bcheckrc](orig/eoe/cmd/initpkg/bcheckrc.sh) and [brc](orig/eoe/cmd/initpkg/brc.sh). They access /hw, check partitions, create links, update /etc/mtab and mount additional filesystems. A normal local root is expected to be writable. Use `initfile=/sbin/bsh` to diagnose a single exec if bsh is installed. An interactive shell also needs open standard descriptors.
* The first target is a clean EFS partition in a top-level ROMFS file. IP64 keeps a sparse sector index and reads file ranges directly into IRIX buffers. The root image stays on flash. A separate [sparse RAM disk](n64/README.md#writable-var) backs `/var`. Firmware, ROM, directory, allocation table and image must all fit in cartridge flash. A full IRIX installation may exceed that capacity. XFS images require an XFS-enabled build.

## Measuring memory during boot

1. Use the measured IP64 o32 EFS build as the baseline. Measure the added cost of XFS if the disk image requires it. The unix.mr image offers another comparison, though [MINIROOT](orig/irix/kern/master.d/kernel) changes swap setup.
2. Calculate the highest physical address from PT_LOAD and p_memsz, including alignment and holes. Compare with `kend` in [mlsetup](orig/irix/kern/os/startup.c). The disk size of /unix cannot predict RAM use. An 8 MiB console has 2,048 pages. If the first free page is at 6 MiB, only 512 pages remain.
3. Repeat the [memory measurements](n64/README.md#physical-layout) with the target disk image and extend them through swap setup and sysinit. The tree provides LOWMEMDATA_DEBUG and counters in [main.c](orig/irix/kern/os/main.c). With 8 MiB, default tuning in [subr.c](orig/irix/kern/os/subr.c) yields 72 process slots and 151 buffers. A 50-page minarmem reserve is 200 KiB. These individual costs and limits cannot predict the full working set.
4. Root mounts before `sd_init(1)`. IP64 skips swap registration when the configured size is zero and continues to PID 1. More swap cannot solve exhaustion during the root mount. The [SGI XFS guide](orig/eoe/books/XFS_AG/intro.sgm) recommends 32 MB, while [xfs_mount.c](orig/irix/kern/fs/xfs/xfs_mount.c) accounts for machines with 16 MiB or less. The 8 MiB check in tlbinit limits maxpmem and gives no guarantee that boot will succeed.

Success means repeatedly starting the stock init, completing sysinit, logging in over serial and running several stock commands without exhausting memory or stalling on swap. Running a single ELF tests only part of that path.

# Full o32 development system on USB

Build at the repository root on macOS. The two profiles use separate
directories. The 48 MiB cartridge build remains available with
`make sdk-rootfs65`.

```sh
make -j6 usb-rootfs65
make -j6 ares-usb-full
```

| Output | Use |
| --- | --- |
| `out/irix-dev65.z64` | Boot ROM for N64cart |
| `out/dev/usb-irix65/irix.efs` | Raw 1 GiB EFS partition image for the flash drive |
| `out/macos-efs/accounts/passwords` | Initial passwords for the production image |
| `out/dev/usb-irix65/test.efs` | Disposable ares image with test accounts and an optional SGI package |
| `out/ip64-ares/irix-dev65-root-full.log` | Guest console transcript |

## Inputs and contents

Use the [IRIX 6.5 prerequisites](README.md#irix-65-source-build) and
[IDO 7.1 and OS2.0L distribution directories](README.md#inputs).
The USB profile also reads the `ultra` product descriptor, the descriptors
and `.man` images for `c_dev`, `compiler_dev` and `compiler_eoe`, and these files.

| Make variable | Default | Purpose |
| --- | --- | --- |
| `KIT_ISO` | `$(INST_ROOT)/ISOs/n64kit52.iso` | `isoinfo` extracts the SGI kit from the Joliet tree. Set `KIT_ARCHIVE` to an existing `n64kit52.tgz` to skip ISO extraction. |
| `BSD_CMD` | `/Volumes/Distr/IRIX/src/RISC_os-src/bsd_cmd` | BSD `nroff`, `troff`, `tbl`, `eqn`, `neqn` source directories and `roff-lib` data |
| `EQNCHAR` | `/Volumes/Distr/IRIX/src/ultrix42-src/usr/pub/eqnchar` | Equation character definitions |
| `MIPSPRO73` | `$(INST_ROOT)/IRIX/irix65x/mipspro-7.3/dist` | o32 EDG front end from `c++_fe.idb` and `c++_fe.sw` |
| `IRIX62` | `$(INST_ROOT)/IRIX/irix62` | `devf/c++_dev.{idb,hdr,sw}` and `devopts-7.1/dist/c++_eoe.{idb,sw}` |

Use a case-sensitive build directory. The Kit includes both
`Niffeditor2` and `niffeditor2`. All build products stay under `out/`.

The guest uses the source-built o32 system and runtime linker, expanded
IRIX and IP64 headers, IRIX make rules, IDO 7.1 C tools and the
`ultra.dev.base`, `ultra.dev.demo` and `ultra.dev.diag` selections.
The SDK lives under `/usr/src/PR`, `/usr/include`, `/usr/lib` and
`/usr/sbin`. The build skips two IP22 kernel files and the workstation
installation hook. Kit 5.2 is under `/usr/local/n64kit`.
Some workstation software requires graphics libraries or development
hardware unavailable on IP64. Presence in the image does not guarantee
that a program runs.

The IRIX `man` program formats the original source pages on the N64.
It also reads the compiler's packaged manual pages through the
source-built gzip command. Try `man 1 ls`, `man 1 cc`, `man 1m inst`
and `whatis ls`. The wider manual collection describes commands that
are absent from this system as well.

## Installing the EFS

The production EFS occupies exactly 2,097,152 sectors of 512 bytes.
Writing it **replaces all files on the selected partition**. Halt IRIX
before disconnecting the drive. Check the partition size and identity
on the Mac with `diskutil list` and `diskutil info`. Select only the
dedicated, unmounted 1 GiB EFS partition. Never write this image to
the whole drive, a mounted filesystem or the cartridge.

```sh
# Replace both placeholders with the verified partition number on this Mac.
partition=/dev/rdiskNsM
image=out/dev/usb-irix65/irix.efs
sudo dd if="$image" of="$partition" bs=1m && sync
sudo cmp "$image" "$partition"
```

Eject the drive, reconnect it to the powered hub and use the matching ROM.
For GPT slot 2 the [boot settings](../ip64/usb-storage.md#booting-from-usb) are

```text
usbmode=host
root=/hw/disk/usb0p2
rootwait=15
rootrw=0
```

Check `df -k /` after the first boot. For persistent writes, halt and set
`rootrw=1` before restarting. The boot script checks EFS before remounting
it writable. Leave the drive connected until `IP64 halted`.
Use the [native C example](README.md#build-a-native-irix-program-on-the-n64)
or [build a ROM](../sdk/README.md#build-a-demo-and-save-the-rom) in a writable directory.

## Building an original SDK demo

Use a fresh copy in your home directory on writable EFS. A normal user
can build the SDK's `autofill` demo with the unmodified Makefile.

```sh
cd "$HOME"
cp -r /usr/src/PR/demos/autofill .
cd autofill
PMAKE=-J1 make FINAL=1 NOMAKEMASK=1 default
cksum rom
```

`make` reads `#!smake -k` and invokes the installed IRIX `smake`.
`PMAKE=-J1` runs one job at a time. The equivalent direct command is
`smake -J 1 FINAL=1 NOMAKEMASK=1 default`. The SDK selects `-O2` and
`libultra_rom.a` for `FINAL`. `NOMAKEMASK` skips the optional
`makemask` step. The result is the SDK's `rom` file. The separate
`/sdk/N64.mk` examples also install a cartridge-compatible IPL3.
This release build produced identical 1,179,648-byte files on a
physical 8 MiB N64 and in ares with only the default zram swap.

Without `FINAL`, this demo selects `-g` and the 16.8 MiB
`libultra_d.a`. On the 8 MiB console in ares with only the default
zram, the kernel killed `uld` during this link even with a single job.
With 64 MiB of [additional swap](../ip64/usb-storage.md#additional-swap)
on the emulated USB drive, `PMAKE=-J1 make default` completed.
For a smaller link that keeps debug information in the demo objects,
`PMAKE=-J1 make N64LIB=-lultra default` also worked in ares with zram
alone. It selects the regular SDK library `libultra.a`.
Run `make clobber` in the **demo copy** before switching configurations
so make rebuilds objects with the new flags.

## Native C++ and the complete demo build

`CC` uses the o32 IDO driver, EDG front end from the IRIX 6.2 distribution
of MIPSpro 7.3, IDO ucode tools, `uld` and the IDO 7.1 C++ runtime.
The USB build omits the n32 driver wrapper and template prelinker.
Programs relying on automatic template instantiation across multiple
translation units may need explicit instantiations.

```sh
cd "$HOME"
mkdir scratch
TMPDIR=$HOME/scratch
export TMPDIR
echo '#include <iostream.h>' >hello.c++
echo 'int main(){ cout << "IRIX C++" << endl; return 0; }' >>hello.c++
CC -o hello hello.c++ && ./hello
```

Large textures can exhaust the 1 MiB RAM filesystem even with swap.
Use a writable EFS working directory for compiler temporary files.
For an 8 MiB console, first check the partition table as root. If slot 3
is a dedicated swap partition and is absent from `swap -l`, run
`swap -a -p 1 /hw/disk/usb0p3`. Keep the drive attached until halt.

Run the following as an ordinary user. Allow several hours on a real N64.

```sh
cd "$HOME"
mkdir sdk-test && cd sdk-test
/sdk/check-demos >build.log 2>&1
```

The [runner](irix65/check-demos) copies both demo trees, builds the
shared textures first, selects one job even for `#!smake -k -J 4`,
and sets `TMPDIR` to the new EFS directory. It checks the exit status
and expected files for all 53 Makefiles. See `build.log`, `logs/` and
`checksums`. The prebuilt `spin` ROM has no Makefile. SDK ROMs may still
require the [cartridge IPL3 step](../sdk/README.md).

On a physical 8 MiB N64 with the 1 GiB USB EFS, zram and 64 MiB of
USB swap, all 46 targets in `demos` and seven in `demos_old` passed.
The builds took 9 h 6 min 53 s from the first target to the last.
During `spritemonkey`, one sample showed 42.45 MiB of USB swap in use
and a 9,809,920-byte compiler temporary file on EFS. This explains
why adding swap alone cannot make the 1 MiB RAM filesystem sufficient.

The 74 checked outputs include 51 `makerom` images and three
`makedisk` outputs for 64DD (`ddspgame` and the two `reboot` payloads).
Both tools reported the OS version warning and selected their IRIX 6.x
fallback. The test checks compilation and output files. It does not
boot the images. A native IRIX C++ program using `iostream.h` also
compiled and ran on the console.

The full profile builds IRIX `file` with a read-only ELF section reader
and the Perl 5.004 core interpreter without dynamic extensions. The
IP64 image tools read 8-bit planar or RLE SGI images with one to four
channels. `libimage.a` implements `iopen`, `getrow` and `iclose` for
reading. `makemask rom` installs libdragon's compatibility IPL3 in
bytes 64 through 4095. It only supports the single-file SDK invocation.
For the 2.0L `flt2c` build, the image rule verifies the SHA-256 digest
and initializes the texture index to -1 on the untextured path.
The original installation media and extracted SDK remain unchanged.

## Installing SGI packages

[IP64 inst](irix65/inst.c) is a noninteractive installer. Copy the
product descriptor, matching IDB and image to a directory readable by
the guest. The example uses `c_dev`, `c_dev.idb` and `c_dev.man` from
devopts 7.1 in `/mnt/dist`. The ares fixture uses `/sdk/dist` instead.

```sh
inst -f /mnt/dist
inst -n -f /mnt/dist c_dev.man.relnotes
inst -f /mnt/dist c_dev.man.relnotes
showprods -n c_dev
```

The listing describes subsystems in the descriptors. Check that the
image is present, the ABI is o32 and all required shared libraries are
available. The same installer can unpack prebuilt applications.
Use `inst -r /path/to/private-directory -f /mnt/dist product.image.subsystem`
to inspect a package under an existing directory first.

The reader accepts v5, v8 and v9 descriptors and `im001V` images. It
streams individual members, verifies the size and BSD checksum,
and refuses to overwrite a different file. Preview checks names,
headers and paths without decompressing the data. A successful install
updates the product record under `/usr/lib/inst`. The boot script links
`/var/inst` there so the record survives a reboot on writable EFS.

Only regular files, directories and relative symlinks are supported.
File modes are normalized to 0644 or 0755. There is no automatic
dependency resolution, package script execution, device creation,
ownership restoration, upgrade or removal. Installation is atomic per
regular file. An interrupted run can leave earlier files in place.
Resolve the failure and repeat the same selection.

## NIFF tools

Three Kit programs use n32. The [IP64 implementations](irix65/niff.c)
share an o32 executable at the original command paths. The build omits
the n32 `niffapi/libnis.a`, the Intel `sliencl11` and three Windows
executables. The ABI check examines individual ELFs and archive members.

```sh
cd /usr/local/n64kit/niff
nifftools/checknb2 niffapi/yellow-cube.niff > /tmp/cube.nt
nifftools/nt2nb /tmp/cube.nt /tmp/cube.niff
cmp niffapi/yellow-cube.niff /tmp/cube.niff
cd nvfview
./nvf2bin scene.nvf libexample/mgk/chars/animal.nvf /tmp/viewer.bin
```

* `checknb2` checks file and list sizes, tags and record boundaries.
  It uses the Kit's o32 `nb2nt` to print the listing. It does not
  validate the complete scene graph.
* `nt2nb` accepts the text emitted by `nb2nt`. It handles names,
  binary image data and big-endian numeric fields. The original text
  exporter rounds floating-point numbers. A round trip can change them.
* `nvf2bin` writes the viewer header followed by the scene and model.
  It derives frame intervals from ANMF tracks and constant, linear and
  Hermite functions. Animation labels are generated from their index.
  Load the resulting viewer data separately from the viewer ROM.

## Regression test

`make ares-usb-full` boots an 8 MiB console from a disposable GPT drive
behind a USB hub. The test checks the read-only mount, writable remount,
SDK catalog, NIFF round trip, rejected truncated input, static and
animated viewer data, manuals, install preview, install and reinstall.
It also runs `make -n default` and a release build of `autofill` as
`user`, checks both sets of compiler and linker flags, compiles and
runs native IRIX C and C++ programs, builds `bars.z64` and `cptest`,
converts the `topgun` model and tests image conversion and Perl. The
guest adds and removes a dedicated 64 MiB USB swap partition before halt.
The host then compares the installed release notes index against an
independent extraction and checks the embedded NVF modules and key times.
The test never accesses physical USB storage.

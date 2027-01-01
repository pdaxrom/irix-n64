# Choose an IRIX image

Both ports run a big-endian o32 IRIX 6.5.7m kernel. The IRIX versions in the
tables refer to the userland. Sizes refer to the EFS partition
image with default settings. Start with the [host tools](building.md).

## IP64

On Nintendo 64 hardware the cartridge holds the boot ROM even when
IRIX mounts its root filesystem from USB.

| Goal | Make target | EFS | Required inputs | Install |
| --- | --- | --- | --- | --- |
| Log in and run IRIX 6.2 programs | `make` | 13 MiB | [Installed 6.2 tree](../n64/efs/README.md#inputs) | [Standard cartridge kit](../n64/README.md#install-on-n64cart) |
| Run the 6.5 system with disk tools and audio, without a compiler | `make rootfs65` | 16 MiB | [6.5 sources](../n64/dev/README.md#irix-65) | [Standalone ROM and EFS](../n64/README.md#standalone-images) |
| Compile C and build N64 ROMs with the 6.5 SDK | `make sdk-cart-kit65` | 48 MiB | [IDO 7.1 and SDK 2.0L](../n64/dev/README.md#inputs) | [SDK cartridge kit](../n64/sdk/README.md#prepare-the-cartridge) |
| Use C++, manuals, the full demo set and Kit 5.2 | `make usb-rootfs65` | 1 GiB | [Full SDK inputs](full-sdk.md#inputs) | [ROM on N64cart, EFS on USB](../n64/dev/USB.md) |
| Compile on a 6.2 userland | `make dev-rootfs` or `make sdk-rootfs` | 27 or 32 MiB | [6.2 media and compiler](../n64/dev/README.md#irix-62) | [Standalone images](../n64/README.md#standalone-images) |

`make sdk-rootfs65` builds the 48 MiB SDK image without packaging a kit.
See [development image paths and options](../n64/dev/README.md) for the
matching ROM, compiler variants and size overrides. To keep the cartridge
root and mount a [USB data disk](../n64/ip64/usb-storage.md#mount-a-data-volume),
use a 6.5 system with disk tools. USB input and Ethernet also work with
the standard multiuser kit.

### Test images

| Make target | Size | Use |
| --- | --- | --- |
| `make ido-probe` | 1 MiB | EFS mount tests without installed IRIX files |
| `make ido-rootfs` | 4 MiB | Direct UART shell |
| `make net-rootfs` | 4 MiB | Shell and DHCP or manual networking |

Both 4 MiB images require [installed files](../n64/efs/README.md#inputs)
and give shell access without authentication. See
[EFS targets and output paths](../n64/efs/README.md#build-and-inspect).
Development builds reserve `test.efs` for the emulator. Install `irix.efs`
on hardware.

## IP63

| Goal | Make target | Result | Required inputs |
| --- | --- | --- | --- |
| Run multiuser IRIX on the Dock | `make ip63-check-multi` | 1 GiB `out/ip63/multi/root.efs` for [microSD](../hexy/TANG.md#microsd-and-bios) | [Full SDK and HexyCore](../hexy/README.md#build-on-linux-and-macos) |
| Test the kernel and peripherals | `make ip63` | 16 MiB `out/ip63/root.efs` with an empty root password | [IP63 development setup](../hexy/README.md#kernel-development), no full SDK |
| Update an existing partition over Ethernet | `make ip63-rescue` | [RAM rescue](../hexy/rescue/README.md) with an empty root password | HexyCore and the build tools. Supply a separate multiuser image for the update. |

Use an isolated test network for passwordless images. For the multiuser build, the
[full SDK](full-sdk.md) supplies the userland. Write the resulting
**IP63** image to microSD so it has the Dock kernel and device configuration.

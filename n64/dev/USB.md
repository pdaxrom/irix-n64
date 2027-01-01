# Install the full SDK on an IP64 USB drive

This procedure puts the boot ROM on N64cart and the root filesystem on
a USB drive. For HexyCore, [build the IP63 image](../../hexy/README.md#build-on-linux-and-macos)
from the SDK output instead.

## Inputs

Prepare the [full SDK inputs](../../docs/full-sdk.md#inputs) and
[build the image](../../docs/full-sdk.md#build). To migrate an existing
cartridge SDK, follow [Copy an existing SDK](../ip64/usb-storage.md#copy-an-existing-sdk)
instead of writing a new image.

## Install on USB

### Upload the ROM

Use `out/irix-dev65.z64` from the [full SDK build](../../docs/full-sdk.md#build).
Switch off the N64 and put N64cart into USB ROMFS mode. From the repository
root, check the cartridge directory. Back up existing files first.

```sh
cart="${N64CART:-$HOME/Work/N64/N64cart}/utils/usb-romfs"
"$cart" list
```

Check that `irix-dev65.z64` fits and the name is free. Upload **only the
ROM** and compare the copy read back from the cartridge.

```sh
(
    set -eu
    umask 077
    check=$(mktemp -d out/cart-check.XXXXXX)
    file=irix-dev65.z64
    "$cart" push "out/$file" "$file"
    "$cart" pull "$file" "$check/$file"
    cmp "out/$file" "$check/$file"
)
```

Continue only after a successful comparison. Close USB ROMFS clients.

### Write the EFS partition

The EFS belongs on a dedicated USB partition of exactly 2,097,152 sectors
of 512 bytes. **Writing the image destroys existing data on that partition.**
Back up the drive. On the Mac, verify the partition with `diskutil list`
and `diskutil info`, then unmount it. Substitute the verified disk and
partition numbers for `N` and `M`. Never use the whole disk.

```sh
partition=/dev/rdiskNsM
image=out/dev/usb-irix65/irix.efs
sudo dd if="$image" of="$partition" bs=1m && sync &&
    sudo cmp "$image" "$partition"
```

After a successful comparison, eject the drive.

### Boot the installed image

With the N64 off, follow the [USB host wiring instructions](../ip64/usb.md#connect-peripherals).
Select `irix-dev65.z64` in ROM Manager and [set the USB root](../ip64/usb-storage.md#select-the-usb-root)
to the block partition you just verified. The partition already contains
the system. Skip formatting and copying with `efscopy`.

Start with `rootrw=0` and check `df -k /`. Keep the drive powered until
`IP64 halted`. Switch to [`rootrw=1`](../ip64/storage.md#checking-the-root-at-boot)
for persistent builds.

## Build in the guest

Use the [full SDK build example](../../docs/full-sdk.md#build-in-the-guest)
to compile `autofill` on a writable root. For a bootable ROM see the
[cartridge examples](../sdk/README.md#build-onetri-in-irix).

## Packages and tools

See [manuals, package installation and NIFF tools](../../docs/full-sdk.md#packages-and-tools).

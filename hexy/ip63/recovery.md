# Recover an IP63 root after a reset

Use this procedure if the BIOS cannot load IRIX from an existing
microSD installation after a reset or power loss. For a planned image
replacement use [RAM rescue](../rescue/README.md).

IRIX sets `EFS_ACTIVE` (`0x7777`) when it mounts a clean EFS for writing.
A clean shutdown restores `EFS_CLEAN`. A reset or power loss can leave
the active flag set. The BIOS requires a clean EFS to read `/unix`, so
boot the kernel over UART. **This mode uses sd0p20 as the root partition.**
The [HG launch stub](../tang/hg-boot.py) fixes this path in the boot
file. **Stop if your IRIX root is on a different partition.**

## Check the root without writing

On the Mac, use `out/ip63/out/unix.sd` from the same IRIX build. From
the repository root, build the loader with `make -C "${PMAX:-../pmax}" uart-boot`.
Use the port name for your adapter in the command below. In the BIOS,
press **Del**, then **C**, type `hg` and release UART B.

```sh
umask 077
python3 hexy/tang/hg-boot.py out/ip63/out/unix.sd
"${PMAX:-../pmax}/build/tang-dock/uart-boot" --fast out/ip63/out/hg.elf \
  'dock:FactoryAIOT Pro' "out/ip63/check-$(date +%s)" --mips2 \
  --expect 'root password for Single User Mode' --console-timeout 600
```

The first boot runs `fsck_efs` without writing to the card. Wait for the
check to finish. If it reports read errors or damaged files, stop and
investigate.

## Repair a dirty superblock

If only the superblock needs repair, open UART B at 115200 baud,
enter the root password and run `/sbin/uadmin 2 1`. Return to `hg`, generate
a new boot file with the command below, then repeat the `uart-boot` command
above.

```sh
python3 hexy/tang/hg-boot.py --repair-root out/ip63/out/unix.sd
```

`--repair-root` lets the standard `/etc/bcheckrc` script repair EFS with
`fsck_efs -g`. When you see `EFS root mounted read-write after check`,
log in as root and run `/sbin/uadmin 2 1` to unmount cleanly.
Then [boot IRIX from the card](../TANG.md#boot). Do not clear the flag manually.

# Update EFS over Ethernet on HexyCore

Rescue boots into RAM over HG. It has its own EFS and a single session
shared by the UART and display. It runs no network login services.
Only `hxupdate` accesses the SD card. The bootloader, FAT filesystem
and partition table stay intact.

If the BIOS cannot read the existing EFS after a reset, start with
[the read-only recovery check](../ip63/recovery.md#check-the-root-without-writing).

## Boot rescue over HG

1. Run `make -j6 ip63-rescue` from the repository root. Rescue builds
   without the full SDK. Prepare the [multiuser EFS](../README.md)
   for installation.
2. On the Mac, build the loader with `make -C "${PMAX:-../pmax}" uart-boot`.
   In the BIOS, press **Del**, then **C**, type `hg` and release UART B.
3. Load rescue over UART B at 3,000,000 baud. If you use a different
   adapter, substitute its port name. Use a new log directory.

```sh
umask 077
"${PMAX:-../pmax}/build/tang-dock/uart-boot" --fast out/ip63/rescue/hg.elf \
  'dock:FactoryAIOT Pro' "out/ip63/rescue/uart-$(date +%s)" --mips2 \
  --expect 'root password' --console-timeout 75
```

4. Open UART B at 115200 8N1 and press **Enter**. The rescue root password
   is empty. Use an isolated network. Run these commands on the console.

```sh
hxupdate probe sd0p20
proclaim -e te0
ifconfig te0
```

On the test card, expect `start=4196352 sectors=2097152`. For another
card, specify the logical MBR partition of type 0x83 that holds the
existing EFS. The partition size must match the image size, be a multiple
of 64 KiB and stay within 2 GiB.

To set a static address, replace `proclaim` with
`ifconfig te0 192.168.1.15 netmask 255.255.255.0 up` and substitute
an unused address.

## Transfer the image

Start the single-use server on the build host. Leave the image unchanged
until the transfer finishes. Set `--bind` to the build host's address and
`--peer` to the board's address. This example uses the test network.

```sh
python3 hexy/rescue/serve.py out/ip63/multi/root.efs --bind 192.168.1.17 --peer 192.168.1.15 --html
```

The server accepts one connection from the board on TCP port 6363.
All traffic travels in clear text. Run **one** of the following commands
on the rescue console, replacing `TOKEN` with the single-use code printed
by the server.

```sh
hxupdate check sd0p20 192.168.1.17 TOKEN
hxupdate apply sd0p20 192.168.1.17 TOKEN
```

`check` compares the contents without writing. **`apply` replaces the
contents of the selected partition.** Restart the server for each command.

On boards with SD DMA, rescue automatically transfers 32 sectors (16 KiB)
per command. Older bitstreams use programmed I/O over SPI. The client skips
matching blocks. It reads back each changed block and compares it byte for
byte with the received data. It writes the block containing the superblock
last.

`NET` shows the percentage of nonzero blocks received. `SD` shows the
percentage of the partition verified. For the most recent batch, the server
reports the network receive, SD read, SD write and readback verification
rates in KiB/s. A dash marks a skipped step. If you used `--html`, open
`out/ip63/rescue/progress.html` in a browser. The page refreshes every
four seconds until the transfer finishes.

If the transfer stops early, repeat `apply` with the same image. Keep the
board powered on and boot only from RAM until the update completes.

After `PASS verified update`, run `uadmin 2 1`. Stop the BIOS countdown
and [boot IRIX from the SD card](../TANG.md#boot).

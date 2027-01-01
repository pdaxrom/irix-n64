# IP63 microSD and EFS

For a new card follow [microSD and BIOS](../TANG.md#microsd-and-bios).
For an existing EFS, [RAM rescue](../rescue/README.md) can update the
partition over Ethernet. If the BIOS cannot read `/unix` after a reset,
start with [EFS recovery](recovery.md).

## Root filesystem and temporary files

The kernel initially mounts the root filesystem read-only. With `rootrw=1`,
`/etc/bcheckrc` checks EFS and enables writes through `uadmin 4 0`. Look for
`EFS root mounted read-write after check`. Check the mode with
`grep ' / ' /etc/mtab` or `hinv -v`. The mount table shows `rw` only after
a successful remount. If the check fails or you omit `rootrw=1`, the root
stays `ro`.

`/var` is a RAM-backed EFS of up to 2 MiB. `/tmp` points to `/var/tmp`.
Copy any files you want to keep before shutting down.

The [BIOS boot example](../TANG.md#boot) requests a writable root.
Use a [clean shutdown](../TANG.md#shutdown) so the BIOS can read the
partition at the next boot.

## SD transfers

For SDHC and SDXC cards, the kernel enables DMA automatically if the
controller supports it. Each command reads or writes 2 to 32 sectors
using a physically contiguous buffer aligned to 512 bytes. The driver
falls back to programmed I/O over SPI for single sectors, unsuitable
buffers and older bitstreams. During boot the kernel polls the controller.
It then waits for interrupts on IP2, which the controller shares with
the UART. Rescue uses the same driver.

See [sd.c](sd.c), [spi.c](spi.c), the [DMA interface](sd-dma.h) and the
[request queue](sd-queue.h). The [EFS write policy](efs-write.h)
controls early submission of sequential writes.

## SD and EFS counters

In the `HX SD DMA` line of `hxcheck stat`, `active=1` means the driver has
enabled the DMA queue. `queue` and `peak` show the current and maximum
queue depths. The `read` and `write` fields each show two counts since boot,
first the number of 512-byte sectors, then the number of successful DMA
commands. `fallback` counts synchronous requests, including those at startup.
When testing the card, watch for increases in `recovered` (completions
without the IRQ handler), `cancel` and `errors`.

With DMA enabled on the EFS root, the kernel submits full buffers for
asynchronous writes once at least 32 KiB of sequential data has accumulated.
EFS groups adjacent disk blocks. If the queue already holds eight or more
requests, the buffers follow the usual delayed write path. Call `fsync()`
to wait for writes to finish and check for errors. `O_SYNC`, `O_DSYNC`
and `O_DIRECT` bypass this mechanism.

On the `HX EFS` line, `pushes` counts early submissions and `deferred`
counts how often the queue depth delayed them. `clusters` counts all
asynchronous EFS write clusters and `sectors` gives their total size in
512-byte sectors. `errors` counts asynchronous write failures.

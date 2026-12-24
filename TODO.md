# IP64 TODO

## Native SDK builds

- [ ] Fix `nld` reservation failures when building `onetri.z64`
  through `make` on an 8 MiB N64 in multiuser mode.

### Reproduce the nld failure

Build with `make sdk-rootfs COMPILER=mipspro73 SDK_ROOTFS_KB=49152`.
The physical test used MIPSpro 7.30, N64 SDK 2.0L, USB Ethernet,
`rootrw=1`, 320×240 RGBA16, a 1 MiB dynamic `/var` and 1 MiB of logical
zram swap. Use the [SDK shell setup](n64/sdk/README.md#start-a-build-session-on-the-n64)
in a fresh directory under `/var`.

Copy `orig/eoe/cmd/deroff/deroff.c` into the working directory on the N64.
Repeat the build sequence from the failing session.

```sh
cc -32 -mips2 -old_ld -v -O2 -o deroff deroff.c
make -f /sdk/N64.mk bars.z64
make -f /sdk/N64.mk clean
make -f /sdk/N64.mk onetri.z64
```

All six `onetri` objects and `codesegment.o` built successfully. During
`makerom`, IRIX reported that `nld` ran out of logical swap space during
`brk/sbrk`. The linker exited with `FATAL 13: Out of memory`.
After the failure, `df -k /var` showed
753 KiB free. Retrying through `make` without the `deroff` files failed
at the same step.

### Workaround and verification

After `make` exits, keep the objects and run the last two recipe steps
directly in the same shell and directory, before building another target.

```sh
T=/usr/src/PR/demos/onetri
makerom -I"$T" -r onetri.z64 "$T/spec" &&
    dd if=/sdk/ipl3_compat.z64 of=onetri.z64 bs=64 skip=1 seek=1 conv=notrunc &&
    cksum onetri.z64
```

This succeeded without changing swap. The 45,296-byte ROM matched the
ares build byte for byte (`cksum` 3143357654) and passed the RSP/RDP and
VI buffer checks in ares.

Compare peak logical memory reservations during `nld` with and without
the parent `make` process. Check both a fresh boot and the build sequence
above. Verify repeated builds through the unmodified guest makefile on
hardware and compare the ROMs with those built by
`make ares-sdk COMPILER=mipspro73 SDK_ROOTFS_KB=49152`.

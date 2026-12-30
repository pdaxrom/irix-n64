# Kernel configuration with lboot

The [host build](host.mk) compiles the offline parts of SGI lboot on Linux and macOS.
It reads the board configuration and ELF symbols, then generates device
tables, tunables and an ordered module list. It supports static builds with
`NOPROBE: 1`. Hardware probes and live module operations are disabled.

## IP64

Run these targets from the repository root after [host setup](../ido/README.md#inputs).

| Command | Purpose |
| --- | --- |
| `make lboot` | Build `out/ido-62/lboot/lboot` |
| `make master` | Generate `out/ido-62/sysgen/master.c` and `sysgen/modules` |
| `make check-lboot` | Test driver discovery, tunables and invalid configurations |
| `make compare-lboot` | Check the default tables and exact module order against [IP64.sha256](IP64.sha256) |

Edit [system](../ip64/system) and driver definitions such as
[cartuart](../ip64/cartuart) in the source tree. [modules.mk](modules.mk)
assigns objects to archives. Keep the module order and repeated archives
when comparing builds. The [empty EDT patch](../ip64/empty-edt.patch)
allows the compiler to represent a zero-entry equipment table.

To try a private configuration, override `SYSTEM`, `MASTER_D`, `MTUNE`
or `STUNE`. After the first build, try a temporary tunable and restore the
default configuration from the repository root.

```sh
printf 'ngroups_max,32 = 25\n' > out/test.stune
make master STUNE=out/test.stune
grep '^int.*ngroups_max =' out/ido-62/sysgen/master.c
make master
```

To compare against an [Indy build](../native/README.md), fetch its
configuration with `make native-master INDY=user@indy`, then run
`make native-compare-lboot`. For another saved reference use
`make compare-lboot REFERENCE=/path/to/master.c`.

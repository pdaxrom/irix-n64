# Build IP64 on an Indy

Use this path to compile the kernel with MIPSpro on IRIX and package the
ROM on the Mac. The [local build](../ido/README.md) works without an Indy.

## Requirements

* Mac with the [N64 tools and board sources](../../docs/building.md),
  original IRIX 6.5.7m sources in `orig/` and SSH access to the Indy.
* Indy with IRIX, MIPSpro 7.30 with o32 support, Git, bash, smake,
  lex, yacc, libelf, gzip and the standard IRIX binary tools.

## Build and test

Run on the Mac from the repository root. `native-upload` creates
`~/irix657m-o32` on the Indy and transfers the private source archive.
Skip that step if the tree already exists.

```sh
export INDY=user@indy
make check-patches
make native-upload
make native
make native-test
```

`make native` transfers board sources, runs the [IP64 build](../ip64/build),
fetches `out/unix.n64` and pairs its ROM with the locally built
4 MiB IRIX 6.5 test image in
`out/n64cart/`. This image opens a shell on UART without authentication.
Use `make native-n64` for the kernel and ROM only.
Inspect `~/irix657m-o32/ip64/logs/native` on the Indy for link failures.

Use `make native-measure` for ELF sizes or [compare lboot tables](../lboot/README.md)
with the Mac build. For the separate IP20 size comparison, `make check-ip20`
builds and checks `out/ip20-65/` locally. `make native-ip20` builds it on
the Indy. Keep the host's `/unix` intact.

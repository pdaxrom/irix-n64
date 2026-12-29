#!/bin/bash
set -euo pipefail
D=out/ip63
target=$PWD/$D/peripherals.tgz
dir=$(mktemp -d "$D/suite.XXXXXX")
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/out/ip63" "$dir/hexy"
mkdir "$dir/hexy/tests"
cp hexy/tests/*.{sh,inc,cmd,py,hpp,v} hexy/tests/commands "$dir/hexy/tests/"
cp hexy/tests/suite.sh "$dir/run.sh"
cp "$D/root.efs" "$dir/"
sh hexy/tests/trace.sh "$D/out/unix.ip63" "$dir/out/ip63/trace.txt"
awk '$1=="sbin" && $2~/^d/{inside=1;next} inside && $1=="$"{exit} inside{print $1}' \
    hexy/efs/root.proto | LC_ALL=C sort >"$dir/manifest"
cd "$dir"
shasum -a 256 root.efs manifest run.sh hexy/tests/* out/ip63/trace.txt >inputs.sha256
COPYFILE_DISABLE=1 tar --format=ustar -czf "$target" run.sh hexy out root.efs inputs.sha256 manifest

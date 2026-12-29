#!/bin/bash
# Test the C host client on the Verilator loopback port. No serial path.
set -euo pipefail
client=${CLIENT:?}
test -x "$client" && test -x ./driver && test -f card.img
unset IP63_PRELOAD PMAX_BIOS_KEYS
shasum -a 256 card.img >hg.before
dd if=card.img of=hg.expected bs=512 count=1 2>/dev/null
./driver 0 "$PWD/card.img" 150000000 >hg.log 2>hg.events &
pid=$!
trap 'if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi' EXIT
for ((i=0;i<1800;i++)); do
    port=$(awk '/^READY [0-9]+$/ {print $2;exit}' hg.log)
    if [[ -n $port ]]; then break; fi
    kill -0 "$pid"
    sleep .1
done
[[ $port =~ ^[0-9]+$ ]]
"$client" --sd "tcp:$port" read 0 1 hg.actual
wait "$pid"
pid=
cmp hg.expected hg.actual
shasum -a 256 -c hg.before
grep -aE 'PASS Tang RTL .*writes=0' hg.log
grep 'RX_BL8=0 ' hg.events

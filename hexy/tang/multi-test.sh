#!/bin/bash
# Reuse the verified release2 SD and Tang model, including the read-only
# sector backend. Preload the two ELF segments exactly as HG would.
set -euo pipefail
umask 077
cd "${MU:-out/ip63/tang11/multi}"
mkdir -p sim
cd sim
test -x ../../release2/sim/driver
python3 - <<'PY'
from pathlib import Path
import struct
elf = Path('../hg.elf').read_bytes()
entry, offset = struct.unpack_from('>II', elf, 24)
if entry != 0x80f00000 or struct.unpack_from('>HH', elf, 42) != (32, 2):
    raise ValueError("expected the HG stub")
with open('preload.bin', 'wb') as f:
    end = 0x80020000
    for i in range(2):
        kind, start, va, pa, size, mem = struct.unpack_from('>6I', elf, offset + i * 32)
        if kind != 1 or va != pa or pa < end or size > mem or start+size > len(elf):
            raise ValueError("invalid segment")
        f.seek(pa - 0x80020000)
        f.write(elf[start:start+size])
        end = pa + mem
m = ['3c0880f0','01000008','00000000'] + ['00000000'] * (2560 - 3)
for name,part in [('monitor',m),('monitor-low',m[:2048]),('monitor-high',m[2048:])]:
    Path(name+'.hex').write_text(''.join(x+'\n' for x in part))
PY
unset IP63_COMMANDS KEYBOARD SLOW NO_MOUSE PMAX_BIOS_KEYS IP63_EBR
# Multi-user starts Proclaim and two gettys. The simulated PHY has no
# DHCP server, so the client must time out and fork before init continues.
cycles=${IP63_MULTI_CYCLES:-10000000000}
[[ $cycles =~ ^[1-9][0-9]*$ ]] || { echo 'invalid IP63_MULTI_CYCLES' >&2; exit 2; }
LOCAL=1 IP63_PRELOAD="$PWD/preload.bin" ../../release2/sim/driver - \
    "$PWD/../../release2/sim/sd-test.img" "$cycles" 'console login:' --rom >rtl.log 2>events.log || {
    tail -n 6 uart.log events.log >&2
    exit 1
}
grep -F 'IP63 sd0p20 2097152 sectors read-only' uart.log
grep -F 'EFS root mounted read-only' uart.log
grep -F 'console login:' uart.log
grep 'PASS Tang RTL .*writes=0' rtl.log

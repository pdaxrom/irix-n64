#!/bin/bash
# Run sd-late.elf on the same Verilator model as the full p20 test.
set -eu
tc=${N64_INST:-$HOME/Library/n64-toolchain}/bin/mips64-elf
p=${PMAX:-../pmax}
d=out/ip63/tang11
test -x "$d/release2/sim/driver"
bash hexy/tang/probe.sh
mkdir -p "$d/replay-sim"
"$tc-ld" -EB -m elf32ebmip --gc-sections --defsym=smoke_address=0x80020000 \
    -T "$p/tests/sdboot_uart_payload.ld" -o "$d/replay-sim/late.elf" "$d/start.o" "$d/sd-late.o"
"$tc-objcopy" -O binary "$d/replay-sim/late.elf" "$d/replay-sim/late.bin"
cd "$d/replay-sim"
python3 - <<'PY'
from pathlib import Path
m=['3c088002','01000008','00000000']+['00000000']*(2560-3)
for name,part in [('monitor',m),('monitor-low',m[:2048]),('monitor-high',m[2048:])]:
    Path(name+'.hex').write_text(''.join(x+'\n' for x in part))
# Sparse read fixture. Match CSD, partition metadata and only the three data LBAs.
with open('fixture.img','wb') as f, open('../release2/root.efs','rb') as efs:
    f.truncate(124735488*512)
    for path in Path('../before').glob('after-*.bin'):
        lba=int(path.stem.split('-')[1])
        if lba < 4196352 or lba >= 6293504:
            f.seek(lba*512)
            f.write(path.read_bytes())
    for lba in (4448096,4448420,4373893):
        f.seek(lba*512)
        efs.seek((lba-4196352)*512)
        f.write(efs.read(512))
PY
IP63_PRELOAD="$PWD/late.bin" ../release2/sim/driver - "$PWD/fixture.img" 60000000 'IP63 REPLAY END' --rom >rtl.log 2>events.log
cat uart.log
grep -q 'LATE RX PASS' uart.log
grep 'PASS Tang RTL .*writes=0' rtl.log

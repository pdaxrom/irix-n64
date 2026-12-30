#!/bin/bash
# Run on the simulator host, inside a private directory. No devices.
set -euo pipefail
root=$PWD
: "${PMAX:?Set PMAX to the HexyCore source directory}"
: "${WORKSPACE:?Set WORKSPACE to the Verilator workspace}"
sim=${TANG_OUT:-"$WORKSPACE/build/tang-dock"}
bios=${BIOS:-"$PMAX/build/bios/HEXYBE.BIN"}
if [[ ! -f $bios || ! -s $bios ]]; then
    printf 'Missing or empty BIOS: %s\nRun make -C "%s/bios" both\n' "$bios" "$PMAX" >&2
    exit 1
fi
export PATH="$HOME/Work/FPGA/toolchains/tang-sim/usr/bin:$PATH"
if [[ -z ${MODEL:-} ]]; then
    test -x "$sim/sim/obj/Vtang_dock_sim"
    # The stock Tang simulator resets in LE and switches to BE in the ROM.
    HX_BIG_ENDIAN=2
fi
test "$(stat -c %s root.efs)" = 16777216
if [[ -n ${CANDIDATE:-} ]]; then
test -f "$CANDIDATE"
cp "$CANDIDATE" card.img
python3 hexy/tests/image.py card.img root.efs "$bios"
else
printf 'sd0p2:/unix\n' > HEXYBE.CFG
printf 'kernname=/unix\ninitstate=s\n' > SD0P2.ENV
bash "$PMAX/tests/tang-sd-image.sh" card.img --boot "$(dirname "$(command -v mcopy)")" "$bios" HEXYBE.CFG SD0P2.ENV
# p2 type 83, LBA 65536, length 32768 sectors in little-endian MBR.
printf '\000\000\000\000\203\000\000\000\000\000\001\000\000\200\000\000' |
    dd of=card.img bs=1 seek=462 conv=notrunc status=none
if [[ -n ${IP63_EBR:-} ]]; then
    # Use an extended container instead of p2. Put logical p5 at +2048.
    test "${DIRECT:-0}" = 1
    printf '\000\000\000\000\017\000\000\000\000\000\001\000\000\210\000\000' |
        dd of=card.img bs=1 seek=462 conv=notrunc status=none
    printf '\000\000\000\000\203\000\000\000\000\010\000\000\000\200\000\000' |
        dd of=card.img bs=1 seek=$((33554432+446)) conv=notrunc status=none
    printf '\125\252' | dd of=card.img bs=1 seek=$((33554432+510)) conv=notrunc status=none
    truncate -s $((33554432+1048576)) card.img
fi
cat root.efs >>card.img
fi
sha256sum card.img >card.before
if [[ ${PREPARE_ONLY:-0} == 1 ]]; then
    python3 hexy/tests/image.py card.img root.efs "$bios"
    exit
fi
if [[ -n ${MODEL:-} ]]; then source hexy/tests/full-driver.sh; else source hexy/tests/driver.sh; fi
export IP63_COMMANDS="$(cat hexy/tests/commands)"
PMAX_BIOS_KEYS=b ./driver - "$root/card.img" "$1" "$2" --rom 2> >(tee events.log >&2) | tee "$root/rtl.log"
sha256sum -c card.before
test "${DIRECT:-0}" = 1 || grep -Fq 'HexyCore GO sd0p2:/unix' uart.log
grep -Eq 'PASS Tang RTL .* writes=0$' "$root/rtl.log"
if [[ -n ${IP63_EBR:-} ]]; then
    grep -Fq 'IP63 sd0p5 32768 sectors read-only' uart.log
    grep -Fq '[Count wrap cycle ' rtl.log
fi
if grep -Eq 'PANIC:|FAULT vector=|IP63 O32 FAIL|IP63 handoff error' uart.log; then
    exit 1
fi
case "$2" in
    IP63-LOGIN-OK|IP63-SHELL-OK|IP63-LONG-OK|IP63-EOF-OK)
        grep -Fq 'IRIX Release 6.5-IP63_O32 IP63' uart.log
        grep -Fq 'EFS root mounted read-only' uart.log
        grep -Fq 'SINGLE USER MODE' uart.log ;;
esac
case "$2" in
    IP63-SHELL-OK|IP63-LONG-OK)
        tr -d '\r' <uart.log >uart.txt
        grep -Fxq IP63 uart.txt
        grep -Fxq IP63-test uart.txt
        grep -Fq 'is:s:initdefault:' uart.txt
        grep -Fq 'IP63-SHELL-OK' uart.txt ;;
    "IP63 SIGFPE PASS")
        grep -Fq "IP63 EROFS and RAM EFS PASS" uart.log
        grep -Fq "IP63 O32 fork wait COP1 PASS" uart.log ;;
    IP63-EOF-OK) grep -Fq 'IP63-INT-OK' uart.log ;;
esac
if [[ $2 == IP63-LONG-OK ]]; then
    grep -Fq '[Count wrap cycle ' rtl.log
    awk '/^# sleep 92$/ { state=1 }
         state==1 && /^# uname -m$/ { state=2 }
         state==2 && /^IP63$/ { state=3 }
         state==3 && /^IP63-LONG-OK$/ { ok=1 }
         END { exit !ok }' uart.txt
fi

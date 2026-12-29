#!/bin/bash
# Run locally on macOS against a sparse fixture prepared by hexy/sd/layout.py.
set -euo pipefail
export PATH=/opt/homebrew/opt/gnu-sed/libexec/gnubin:/opt/homebrew/opt/make/libexec/gnubin:$PATH
export PMAX=$(cd ../pmax && pwd)
export VERILATOR_INCLUDE="$(verilator -getenv VERILATOR_ROOT)/include"
export IP63_LARGE_IMAGE=1 DIRECT=0 PMAX_BIOS_KEYS=b
unset LOCAL KEYBOARD SLOW NO_MOUSE
root=$PWD
cd "${IP63_FULL_DIR:-out/ip63/full-v2}/sim"
test -f sd-test.img
test -L hexy || ln -s "$root/hexy" hexy
mkdir -p out/ip63 firmware
candidate="$root/${IP63_FULL_SOURCE:-out/ip63/peripherals/rc4}"
(cd "$root" && sh hexy/tests/trace.sh "$candidate/unix.ip63" "$OLDPWD/out/ip63/trace.txt")
cp "$candidate/monitor.hex" firmware/monitor.hex
sim=$PWD
export MODEL=$PWD
if [[ ! -f obj/Vtang_dock_sim__ALL.a ]]; then
    bash hexy/tests/model.sh >model.log 2>&1
fi
source hexy/tests/full-driver.sh
export IP63_COMMANDS="$(cat hexy/tests/full.cmd)"
./driver - "$PWD/sd-test.img" 18000000000 HX-FULL-OK --rom >rtl.log 2>events.log
for message in 'HexyCore GO sd0p20:/unix' 'IP63 sd0p20 2097152 sectors read-only' \
    'Entering Single User Mode' 'HX EROFS RAM PASS' 'HX CHECK PASS' \
    'Root sd0p20, EFS read-only' 'Hello from IRIX, int 4, pointer 4' \
    'IP63-IDO-OK' 'ido=0' 'HX-FULL-OK'; do
    grep -Fq "$message" uart.log
done
grep -Eq 'PASS Tang RTL .* writes=0$' rtl.log
tail -1 rtl.log

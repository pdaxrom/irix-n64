#!/bin/bash
# Unpack one bundle per candidate. Use only a regular image under this directory.
set -euo pipefail
cd "$(dirname "$0")"
: "${PMAX:?Path to HexyCore sources}"
: "${WORKSPACE:?Path to PMAX build workspace}"
export PATH="$HOME/Work/FPGA/toolchains/tang-sim/usr/bin:$PATH"
export MODEL=${MODEL:-"$PWD"}
mode=${1:-prepare}
unset LOCAL KEYBOARD SLOW NO_MOUSE ACCEL IP63_EBR IP63_PRELOAD
export DIRECT=0
if [[ $mode == prepare ]]; then
    sha256sum -c inputs.sha256
    if [[ ! -f $MODEL/obj/Vtang_dock_sim__ALL.a ]]; then
        test "$MODEL" = "$PWD"
        bash hexy/tests/model.sh >model.log 2>&1
    fi
    unset CANDIDATE
    PREPARE_ONLY=1 bash hexy/tests/rtl.sh
    sha256sum card.img root.efs "$MODEL/obj/Vtang_dock_sim__ALL.a" >candidate.sha256
    exit
fi
limit=12500000000
case $mode in
    bare) goal=HX-BARE-OK ;;
    local) export LOCAL=1 KEYBOARD=1 SLOW=1; goal=HX-LOCAL-OK ;;
    key100) export LOCAL=1 KEYBOARD=1 NO_MOUSE=1; goal=HX-KEY100-OK ;;
    mixed) export LOCAL=1; goal=HX-MIXED-OK; limit=19300000000 ;;
    *) echo "use prepare, bare, local, key100 or mixed" >&2; exit 2;;
esac
sha256sum -c inputs.sha256
sha256sum -c candidate.sha256
export CANDIDATE="$PWD/card.img"
mkdir "$mode"
cp -r hexy out root.efs manifest "$mode/"
cd "$mode"
if [[ $mode != bare ]]; then : >hexy/tests/commands; fi
cat "hexy/tests/$mode.cmd" >>hexy/tests/commands
date -u
time bash hexy/tests/rtl.sh "$limit" "$goal"
cmp "$CANDIDATE" card.img
python3 hexy/tests/verify.py "$mode"
date -u

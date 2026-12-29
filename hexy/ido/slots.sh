#!/bin/sh
# The SGI lreg/sreg pseudo-ops address 8-byte kernel register slots even
# under O32. In BE their low words are at +4. PDA scratch saves have to
# stay single instructions (also used in branch delay slots).
set -eu
cd "$1/ml"
for src in ml.h *.s LOCORE/*.s; do
    if grep -Eq '(lreg|sreg)[[:space:]]+[^,[:space:]]+,' "$src"; then
        sed -E '
          s/(^|[[:space:];])lreg[[:space:]]+([a-zA-Z0-9]+),[[:space:]]*/\1lw \2,4+/g
          s/(^|[[:space:];])sreg[[:space:]]+([a-zA-Z0-9]+),[[:space:]]*((EF_|PCB_|JB_)[a-zA-Z0-9_*]+\([a-zA-Z0-9]+\))/\1sw zero,\3; sw \2,4+\3/g
          s/(^|[[:space:];])sreg[[:space:]]+([a-zA-Z0-9]+),[[:space:]]*/\1sw \2,4+/g
        ' "$src" > "$src.ip63"
        sed -i.bak "s/4+_assregs+/_assregs+4+/g" "$src.ip63"
        rm -f "$src.ip63.bak"
        mv "$src.ip63" "$src"
    fi
done

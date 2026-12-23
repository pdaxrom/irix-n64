# Check the actual MIPSpro instructions for the three wired writes.
# Use objdump -z so it prints every consecutive nop.
/^[[:xdigit:]]+:/ {
    if (after) {
        if ($2 != "00000000") bad = 1
        --after
    }
    if ($3 == "tlbwi") {
        if (before < 3) bad = 1
        ++writes
        after = 3
    }
    before = ($2 == "00000000") ? before + 1 : 0
}
END {
    if (writes != 3 || after || bad) {
        print "Check the three IP64 resume TLB writes and CP0 spacing"
        exit 1
    }
}

# Match instructions in the exact MIPSpro image that accompanies the ROM.
/^[0-9a-f]+ <.*>:/ { fn = $2; next }
fn == "<mrupdatef>:" && $2 == "afb20020" { save = $1 }
fn == "<mrupdatef>:" && $2 == "8fb20020" { restore = $1 }
fn == "<vpgrp_qlookup_locked>:" && !lookup { lookup = $1 }
fn == "<vn_rele>:" && /jal.*<splhi>/ && !call { call = $1; target = $4 }
fn == "<copy_locked_page>:" && !locked { locked = $1 }
fn == "<page_copy>:" && !copy { copy = $1 }
fn == "<elfexec>:" && /jal.*<kvpalloc>/ { execCall = $1; alloc = $4 }
END {
    if (!save || !restore || !lookup || !call || !target || !locked || !copy || !execCall || !alloc) {
        print "Check the MIPSpro frame and call sites in this ELF" > "/dev/stderr"
        exit 1
    }
    pcs = save " " restore " " lookup " " call " " target " " locked " " copy " " execCall " " alloc
    gsub(/:/, "", pcs)
    print pcs
}

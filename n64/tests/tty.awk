# Require actual shell results in addition to observed exece traps.
BEGIN {
    split("cat grep wc expr uname stty ls sed echo date", tools)
    split("IP64-Y LS-0 TTY-OUT SIGNAL-130 EOF-0 42 is:s:IP64default: EXTERNAL-OK DONE-0", lines)
}
/^IRIX Release .* System V\r$/ { banner_crlf = 1 }
{
    sub(/\r$/, "")
    seen[$0]++
}
/31 rows; 99 columns/ { size_ok = 1 }
/^intr = \^C;/ { intr_ok = 1 }
/^IRIX .* IP64$/ { uname_ok = 1 }
/^IP64 \/var EFS limit=[0-9]+ KiB allocated=2 pages$/ { sparse = 1 }
/^INIT: .*utmp/ { utmp_error = 1 }
/^-.* \/var\/adm\/utmpx?$/ { accounts++ }
/^ *[0-9]+ +\/sbin\/echo$/ { source_bytes = $1 }
/^ *[0-9]+ +\/var\/example$/ { copied_bytes = $1 }
/^ +1$/ { pipeline_ok = 1 }
/ GMT [0-9][0-9][0-9][0-9]$/ { date_ok = 1 }
function require_match(ok, what) {
    if (!ok) {
        print "TTY check failed for " what
        failed = 1
    }
}
END {
    require_match(banner_crlf, "kernel console CRLF")
    require_match(seen["IP64 UART=" (seen["PASS case 7"] ? "IRQ" : "poll") " USB=off"], "firmware UART mode")
    for (i in tools) {
        require_match(seen["EXEC /sbin/" tools[i]], "exec " tools[i])
        require_match(seen[tools[i]], "ls entry " tools[i])
    }
    for (i in lines) require_match(seen[lines[i]], lines[i])
    require_match(seen["INIT: SINGLE USER MODE"], "init")
    require_match(sparse && accounts == 2 && !utmp_error, "IRIX accounting in sparse /var")
    require_match(source_bytes > 4096 && source_bytes == copied_bytes && seen["VAR-OK"], "writable /var")
    require_match(seen["VAR-OK"] == 1 && seen["ADM-OK"] == 1, "distinct /var and /var/adm directory blocks")
    require_match(seen["# /sbin/stty -a < /dev/tty"], "prompt and command echo")
    require_match(seen["# NOECHO-OK"] && !seen["# echo NOECHO-OK"], "disabled echo")
    require_match(size_ok && intr_ok, "termio and window size")
    require_match(uname_ok && date_ok, "uname and date")
    require_match(pipeline_ok, "cat | grep | wc")
    exit failed
}

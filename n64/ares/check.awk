# Reject the first ls fault even if sh recovers and runs the next command.
{ sub(/\r$/, "") }
multi && /^IP64 SRAM kernname=\/unix$/ { env = 1 }
multi && /^IP64 SRAM videotiming=(320x240|640x480)$/ { timing = 1 }
multi && /^IP64 SRAM videodepth=(16|32)$/ { depth = 1 }
multi && /^WARNING: .*Kernname/ { bad = 1 }
multi && FILENAME ~ /\.log$/ && /tvonly|IRIX TV login/ { bad = 1 }
multi && /^uartonly$/ { uartSession = 1 }
multi && /^LSUSB-OK$/ { lsusb = 1 }
multi && /^Bus [0-9][0-9][0-9]/ { unexpectedHost = 1 }
multi && FILENAME ~ /\.log$/ && /^IRIS$/ { hostnames++ }
multi && FILENAME ~ /\.log$/ && /^intr = \^C;/ { uartIntr++ }
multi && /^UART-SIGNAL-130$/ { uartSignal = 1 }
multi && /24 rows; 80 columns/ { uartSize = 1 }
multi && /^crw.* root +root .* \/hw\/ttyd1$/ { uartOwner = 1 }
multi && /^crw.* user +users .* \/hw\/tport$/ { videoOwner = 1 }
multi && /^UX:login: ERROR: Login incorrect$/ { rejected = 1 }
multi && /^TV phase=7 .*UART prompts=12/ { videoSession = 1 }
multi && $1 == "root" && $2 == 1 && $3 == 0 && $NF == "/etc/init" { initSeen = 1 }
multi && $1 == "root" && $3 == 1 && $NF == "/usr/etc/syslogd" { syslogd++ }
multi && $1 == "root" && $3 == 1 && $NF == "/usr/etc/inetd" { inetd++ }
multi && $3 == account && /^ECM Telnet (root|user) login, uname, ps and logout on ttyq0$/ { telnet = 1 }
multi && /^crw-rw-rw- .* 10, *80 .* \/var\/adm\/conslog$/ { logDevice = 1 }
multi && /^crw-r--r-- .* 41, *0 .* \/dev\/klog$/ { kernelDevice = 1 }
multi && /^SYSLOG-BEGIN$/ { inLog = 1 }
multi && /^SYSLOG-END$/ { inLog = 0 }
inLog && /:IRIS syslogd: restart$/ { logStarted = 1 }
inLog && /:IRIS unix: IRIX Release / { logKernel = 1 }
inLog && /:IRIS login\[[0-9]+\]: root on \/dev\/ttyd1$/ { logUart = 1 }
inLog && /:IRIS login\[[0-9]+\]: user on \/dev\/tport$/ { logTv = 1 }
inLog && /:IRIS ip64check: local-message$/ { logMessage = 1 }
multi && $1 == "user" && $6 == "tport" && $8 == "-sh" { tvShell = 1 }
multi && $1 == "root" && $6 == "ttyd1" && $8 == "-sh" { uartShell = 1 }
multi && $1 ~ /^[0-9]+$/ && $2 == "ttyd1" && $4 == "ps" { uartPs = 1 }
multi && /^(2000|2025)$/ { clockYear = $1 }
inLog && /:IRIS ntpdate\[[0-9]+\]: step time server 198\.51\.100\.[78] offset / { steps++; backup = /\.8 offset / }
inLog && /ntpdate.*(timed out|no server suitable)/ { timeFailure = 1 }
multi && /^ECM DHCP RENEW ACK$/ { renewed = 1 }
multi && /^KILL-0-[0-9]+$/ { killPid = substr($0, 8) }
multi && /^KILLALL-0-[0-9]+$/ { killallPid = substr($0, 11) }
multi && /^[0-9]+ Terminated$/ { terminated[$1] = 1 }
multi && /Unable to mount \/proc|Cannot (open|stat) \/proc/ { bad = 1 }
multi && /^tvonly$/ { videoEcho = 1 }
multi && /^port0: id=0x0500 .* joypad$/ { pad = 1 }
multi && /^port1: id=0x0200 .* mouse$/ { mouse = 1 }
multi && /^port2: id=0x0000 .* none$/ { absent = 1 }
multi && /^port3: id=0x0002 .* keyboard$/ { kbd = 1 }
multi && /^joypad0: buttons=0x8000 stick=0,0 / { pressed = 1 }
multi && /^mouse1: buttons=0x4000 delta=-7,9 / { moved = 1 }
multi && /^kbd3: led=0x05 / { leds = 1 }
/^COW checked=[1-9][0-9]* wrong=0$/ { cow = 1 }
/^EXEC checked=[1-9][0-9]* wrong=0$/ { execStacks = 1 }
/^IP64 P0-10 / { pi = 1 }
/^IP64 P0-11 / { pi = 1; fb = 1 }
/^IP64 PI DOM1 / { pwd = $4; code = $5; before = $6 }
/^VI (320x240|640x480) RGBA(16|32) foreground=/ { frame = 1 }
/^IP64 TTY open / { tty = $4 }
/^P0 UART=/ { uart = $2 }
/^IP64 UART=/ { uart = $2; usb = $3; normal = 1 }
/^INIT: SINGLE USER MODE$/ { shell = 1 }
/ bin -> sbin$/ { binlink = 1 }
/ console -> \.\.\/hw\/console$/ { consolelink = 1 }
/^# ls \/bin$/ { inBin = 1; next }
inBin && /^# / { inBin = 0 }
inBin {
    for (i = 1; i <= NF; ++i) bin[$i] = 1
    binlist = bin["cat"] && bin["echo"] && bin["grep"] && bin["ls"] && bin["sh"] &&
        bin["sulogin"] && bin["wc"] && bin["sync"] && bin["halt"] && bin["reboot"] && bin["shutdown"]
}
/^0$/ { division = 1 }
/^IP64 stack policy=/ { policy = $3 }
/^EFS root mounted read-only / { root = 1 }
/^# ls$/ { first = 1; next }
first && /^bin +dev +etc +hw +lib +(romfs +)?sbin +tmp +usr +var$/ { listed = 1 }
first && /^# / { first = 0 }
/^IRIX IRIS .* IP64$/ { uname = 1 }
/^42$/ { expr = 1 }
/^ARES-DONE$/ { done = 1 }
/inet 192\.0\.2\.2 / { configured = 1 }
/^usbn0: .*<UP,.*RUNNING/ { running = 1 }
/^DHCPACK 192\.0\.2\.2 mask 255\.255\.255\.0 router 192\.0\.2\.1 DNS 192\.168\.2\.1 lease 3600 seconds$/ && !shell { lease = 1 }
/^nameserver 203\.0\.113\.53$/ { dnsupdate = 1 }
/^DNSservers: 203\.0\.113\.53 *$/ { cacheupdate = 1 }
/^ECM DHCP (RENEW|REBIND) ACK$/ { renewal = $3 }
/^INIT: .*utmp/ { accounting_error = 1 }
/^adm$/ { adm++ }
/^utmp$/ { utmp++ }
/^resolv\.conf$/ { resolver++ }
/^add net default: gateway 192\.0\.2\.1$/ { added = 1 }
/^ *gateway: 192\.0\.2\.1$/ { gateway = 1 }
/^ *interface: usbn0$/ { via = 1 }
/^PING ip64.test \(198\.51\.100\.7\)/ { resolved = 1 }
/^64 bytes from 198\.51\.100\.7:/ { remote++ }
/^[0-9]+ bytes from 192\.0\.2\.1:/ { pong[$1]++ }
/^1 packets transmitted, 1 packets received, 0(\.0)?% packet loss$/ { replies++ }
/^LOOKUP / { queue = substr($4, 4); saved = substr($5, 4) }
/^GOT cmd=1 pc=0040109c / { got = $5 }
/^INJECT pc=800c951c I=0c80384e$/ { injected = 1 }
/^IP64 trap epc=83f00000 ra=800c9524 sp=ffffcba0 cause=00000008 badva=00000000 sr=00008103$/ { trap = 1 }
/^IP64 regs a0=8020a780 a1=00000000 s1=00000001 s2=02000000 .* t9=8020a780 / { regs = 1 }
/^PANIC: KERNEL FAULT/ { panic = 1 }
/^ECM OUT during SPI .* gated=1$/ { overlap++ }
/^SYS_CTRL sample=.* actual=00000011$/ { samples++ }
/^P18 addr=.* actual=00000011$/ { if (!replayed++) firstFault = $2 }
/^IP64 I\/O SYS_CTRL resampled .* count=00000011 status=00000004 / { boot++; firstReport = $5 }
/^IP64 I\/O SYS_CTRL resampled .* count=00000011 status=00000411 / { stable++ }
/^IP64 I\/O SYS_CTRL invalid .* status=00000004 / { invalid++ }
/^IP64 I\/O / { reports++ }
/^IP64 I\/O SSI RX timeout / { timeouts++ }
/^IP64 I\/O SSI data invalid .* count=00000016 status=00000221 / { badData = $6 }
/^IP64 SSI snapshot .* pi=00000000 sr=00000001 ctrl=00000000$/ && $4 == badData { snapshots++ }
/^IP64 I\/O SSI RX timeout .* count=000000f9 status=00000001 / { lostRx = $6 }
/^IP64 I\/O recovered .* count=00000100 / { confirmed = $4 }
/^IP64 I\/O recovered / { recovered++ }
/^IP64 I\/O EFS block .*status=00000005 / { eio++ }
/^PANIC: init died \(why = 2, what = 0xa\) image=init code=5$/ && (io == "persistent" || io == "stuck") { bus = 1; next }
# IP64 enables the RCP interrupt mask (IP2) at boot. The CP0 Compare
# timer (IP7) can also be pending on the injected TLB miss.
/^IP64 PID 1 epc=fa104ec exact=fa104ec badva=fa104ec cause=(8|8008) sr=9d33$/ { miss = 1 }
/^IP64 PID 1 ra=404b90 sp=7fff2930 gp=10008240 t9=fa104ec a0=c8 v0=ffffffff$/ { start = 1 }
/^(Segmentation fault|Bus error|rld_sbrk:|Killed$|ALERT: Process|PANIC:|FAULT |IP64 first panic|USER .*badva=00000000)/ && mode != "F" { print; bad = 1 }
END {
    if (multi) {
        if (!lsusb || unexpectedHost) { print "Expected an empty lsusb in USB device mode"; exit 1 }
        if (hostnames != 2) { print "Expected IRIS from hostname and hostname -s"; exit 1 }
        if (inetd != 1 || !telnet) { print "Missing inetd or Telnet session"; exit 1 }
        if (syslogd != 1 || !logDevice || !kernelDevice || inLog || !logStarted ||
            !logKernel || !logUart || !logTv || !logMessage) {
            print "Missing syslogd, log devices or kernel, login and logger records in /var/adm/SYSLOG"
            exit 1
        }
        if (!renewed || (ntp == "offline" && (clockYear != 2000 || steps || !timeFailure)) ||
            (ntp != "offline" && (clockYear != 2025 || steps != 1 ||
             (ntp == "retry" ? !timeFailure || !backup : timeFailure || backup)))) {
            print "Missing DHCP renewal or unexpected ntpdate result", clockYear, steps, timeFailure
            exit 1
        }
        if (!execStacks || !initSeen || !tvShell || !uartShell || !uartPs ||
            killPid == killallPid || !terminated[killPid] || !terminated[killallPid]) {
            print "Missing exec stack color, procfs, ps or signal checks"
            exit 1
        }
        if (bad || shell || !env || !timing || !depth || !root || !frame || !cow || !lease || accounting_error ||
            !uartOwner || !videoOwner || !rejected || !uartSession || !uartSize || !videoSession || !videoEcho ||
            uartIntr != 2 || !uartSignal ||
            !pad || !mouse || !absent || !kbd || !pressed || !moved || !leds) exit 1
        print "PASS ntpdate", (ntp == "offline" ? "timeout" : "clock step"), "and lease renewal"
        print "PASS inetd, Telnet password rejection,", account, "login, environment, uname, ps, 8208-byte transfer and logout on ttyq0"
        print "PASS sysetup, hostname, hostname -s and IRIS prompts on UART and TV"
        print "PASS syslogd receives kernel, both login and logger records in /var/adm/SYSLOG"
        print "PASS SRAM kernname, DHCP, simultaneous getty/login on UART and TV, logout and rejected password"
        print "PASS Ctrl+C interrupts cat on UART and TV and remains the default after a new login"
        print "PASS exec stack colors, /proc, ps on UART and TV, kill by PID and killall by name"
        print "PASS SI gamepad, mouse, empty port, Randnet typing, editing, raw keyboard permissions and LEDs"
        exit 0
    }
    if (io == "persistent" || io == "stuck") {
        if (io == "stuck" && (samples != 4 || invalid != 1 || reports != 2)) exit 1
        if (io == "persistent" && (timeouts != 3 || reports != 4)) exit 1
        if (eio != 1 || !bus || !miss || !start || bad || shell) exit 1
        print "PASS", io, "bounded I/O failure, EIO and PID 1 SIGBUS at 0fa104ec"
        exit 0
    }
    if (io == "replay") {
        if (replayed != 3 || boot != 1 || firstReport != firstFault || reports != 1) exit 1
    } else if (io == "ctrl") {
        if (samples != 3 || stable != 1 || reports != 1) exit 1
    } else if (io == "once") {
        if (timeouts != 1 || recovered != 1 || reports != 2) exit 1
    } else if (io == "ssi") {
        if (reports != 3 || snapshots != 2 || !badData || lostRx != badData || confirmed != badData || eio) exit 1
        print "PASS consecutive SSI data and timeout faults, verified readback at", confirmed
    } else if (reports || (io == "overlap" && overlap != 1)) exit 1
    if (mode == "F") {
        if (!injected || !first || !trap || !regs || !panic || done) exit 1
        print "PASS injected vn_rele fault (EPC 83f00000, RA 800c9524)"
        exit 0
    }
    print mode, uart, "queue=" queue, "ls.GOT=" got
    if (pi) {
        print pwd, code, "ELF=" sum
        if (pwd != (fb ? "PWD=00000012" : "PWD=00000040") || code != "text=" sum) exit 1
        if (fb && (!frame || before != "before=" sum)) exit 1
    }
    rotor = pi ? mode != "C" : mode == "R"
    if (normal && !cow) print "Missing or incorrectly colored fork stack copy"
    if (normal && !execStacks) { print "Missing or incorrectly colored exec stack"; exit 1 }
    if (normal && usb != (mode == "U" && cartUSB != "0" ? "USB=on" : "USB=off")) exit 1
    if (normal && (!cow || !frame || !shell || !binlink || !consolelink || !binlist || !division)) exit 1
    if (net) {
        if (!running || !configured || !pong[64] || !pong[94] || !pong[1480] || replies != 3 + routed) exit 1
        print "PASS usbn0 ARP, ICMP (98, 128 and 1514 byte frames), twelve ordered replies, OUT retries and OUT during TX"
        if (routed) {
            if (dhcp && (adm != 1 || utmp != 1 || resolver != 1)) {
                print "Missing or duplicate entries in /var and /var/adm"
                exit 1
            }
            if (dhcp && (!lease || !renewal || !dnsupdate || !cacheupdate || accounting_error)) exit 1
            if (dhcp) print "PASS Proclaim sysinit, DHCP", renewal, "and DNS update"
            if (!added || !gateway || !via || !resolved || remote != 1) exit 1
            print "PASS route add/get, DNS and off-subnet ICMP"
        }
    }
    if (!root || (!normal && !tty) || bad || !listed || !uname || !expr || !done ||
        !queue || queue != saved || got != "t9=0f921cb0" ||
        uart != (mode == "I" || mode == "U" ? "UART=IRQ" : "UART=poll") ||
        (policy && policy != (rotor ? "policy=rotor" : "policy=color"))) exit 1
    print "PASS ares " mode
}

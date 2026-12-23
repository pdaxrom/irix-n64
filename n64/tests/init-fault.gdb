# Force an unmapped instruction fetch in the installed init. No ROM edits.
thbreak *($k | (unsigned long long)&prom_autoboot)
set $pc=0x01234000
continue
expect-kernel prom_autoboot
printf "PASS case %d PID 1 fault\n", $mode
monitor quit
quit 0

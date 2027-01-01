# Feed bytes through cart registers only when the target calls
# read(0). A foreground cat receives the interrupt and EOF tests.
# Mode 7 injects one IRQ per line. Keep each line within 64 bytes including CR.
set $line="discard\025echo IP64-X\bY\r" \
    "ls\recho LS-$?\r" \
    "/sbin/cat /sbin/echo > /var/example\r" \
    "/sbin/stty rows 31 columns 99 intr '^C'\r" \
    "/sbin/stty -a < /dev/tty\r" \
    "echo TTY-OUT > /dev/tty\r" \
    "/sbin/stty -icanon min 1 time 0 -echo\r" \
    "echo NOECHO-OK\r" \
    "/sbin/stty icanon echo eof '^D'\r" \
    "/sbin/cat\r\003echo SIGNAL-$?\r" \
    "/sbin/cat\r\004echo EOF-$?\r" \
    "/sbin/cat /etc/inittab|/sbin/grep :initdefault:|/sbin/wc -l\r" \
    "/sbin/expr 40 + 2\r" \
    "/sbin/uname -a\r" \
    "/sbin/ls -1 /sbin\r" \
    "/sbin/sed s/init/IP64/ /etc/inittab\r" \
    "/sbin/echo EXTERNAL-OK\r" \
    "/sbin/ls -l /var/adm/utmp /var/adm/utmpx\r" \
    "/sbin/wc -c /sbin/echo /var/example\r" \
    "echo VAR-OK > /var/example\recho ADM-OK > /var/adm/example\r" \
    "/sbin/cat /var/example /var/adm/example\r" \
    "/sbin/date -u\r" \
    "echo DONE-$?\r"
set $pos=0
set $pending=0
set $shellut=0
set $catut=0
set $txstate=0
set $keywait=0
set $single=0
set $rxbytes=0
# Read the actual monitor thread at the first UART receive in both modes.
define check-rx-stack
  set $rxkt=*(unsigned int*)0xffffffffffffa018
  set $rxsp=(unsigned int)$sp
  # IP64 o32 K_STACK and K_STACKSIZE in the generated assym.h.
  set $rxbase=*(unsigned int*)(($k | $rxkt)+180)
  set $rxbytes=*(unsigned int*)(($k | $rxkt)+188)
  if $rxbytes!=4096 || $rxsp<=$rxbase || $rxsp>=$rxbase+$rxbytes
    printf "Unexpected STREAMS stack sp=%x base=%x size=%u\n",$rxsp,$rxbase,$rxbytes
    quit 1
  end
end
set $lb=(unsigned int*)($k | (unsigned long long)&lbolt)
set $ctl=(unsigned int*)0xffffffffbfd01000
hbreak *($k | (unsigned long long)&cnread)
set $readbp=$bpnum
disable $readbp
# A page containing an exec argument may have left the user TLB.
# Read the kernel's pathname_t after pn_get has copied in the path.
set $exec_ut=0
set $boot_checked=0
hbreak *($k | (unsigned long long)&lookuppn) if $exec_ut && *(unsigned int*)0xffffffffffffa014 == $exec_ut
commands
 silent
 set $path=(char*)($k | *(unsigned int*)$a0)
 printf "\nEXEC %s\n", $path
 # bcheckrc runs two shells before the first console login. Its final
 # exec of uadmin precedes the interactive shell in the minimal image.
 if $_streq($path, "/sbin/uadmin")
   set $boot_checked=1
 end
 if $boot_checked && $_streq($path, "/sbin/sh")
   set $shellut=$exec_ut
 end
 if $_streq($path, "/sbin/cat")
   set $catut=$exec_ut
 end
 set $exec_ut=0
 continue
end
hbreak *($k | (unsigned long long)&systrap) if $v0 == 1059 || ($v0 == 1003 && !$a0)
commands
 silent
 set $ut=*(unsigned int*)0xffffffffffffa014
 if $v0 == 1059
   set $exec_ut=$ut
 else
   set $control=$line[$pos]==3 || $line[$pos]==4
   if $shellut && !$pending && (($ut==$shellut && !$control) || ($ut==$catut && $control))
     if !$line[$pos]
       enable $readbp
     else
       set $pending=1
       if $mode == 7
         enable $irqbp
       else
         if $mode==6 && !$pos
           set $keywait=*$lb+300
           enable $pollbp
         else
           set *$ctl=3
         end
       end
     end
   end
 end
 continue
end
if $mode == 7
  source ../n64/tests/tty-irq.gdb
  thbreak *($k | (unsigned long long)&n64_getc)
  commands
    silent
    check-rx-stack
    continue
  end
else
  # A human at the shell can pause before a key, then wait for its
  # echo before typing the rest. Keep the FIFO empty between those events.
  hbreak *($k | (unsigned long long)&n64_readable)
  set $pollbp=$bpnum
  disable $pollbp
  commands
    silent
    if !$single && *$lb >= $keywait
      set $single=1
      set *$ctl=3
      disable $pollbp
    end
    continue
  end
  hbreak *($k | (unsigned long long)&n64_getc)
  commands
    silent
    if $pending
      if !$pos
        check-rx-stack
      end
      set $ch=$line[$pos]
      set {unsigned int}0xffffffffbfd01004=$ch
      set $pos=$pos+1
      if $single==1
        set $single=2
        set $pending=0
      end
      if $ch==13 || $ch==3 || $ch==4
        set $pending=0
      end
    else
      set *$ctl=2
    end
    continue
  end
end
# Hold TX_FREE low for one attempt. The write service must retry the
# same unsent buffer, including its first byte, without blocking RX.
hbreak *($k | (unsigned long long)&n64_try_write) if $pos && $a1
commands
 silent
 if !$txstate
   set $buf=$a0
   set $len=$a1
   set *$ctl=*$ctl & ~2
   set $txstate=1
 else
   if $a0!=$buf || $a1!=$len
     echo Lost queued UART output\n
     quit 1
   end
   set *$ctl=*$ctl | 2
   set $txstate=2
   if $mode==6
     if $single!=2 || $pos!=1 || $len!=1 || *(unsigned char*)$buf!=$line[0]
       echo Unexpected single key echo\n
       quit 1
     end
     set $single=3
     set $pending=1
     set *$ctl=3
   end
   disable $txbp
 end
 continue
end
set $txbp=$bpnum
continue
expect-kernel cnread
if !$rxbytes
  echo Missing STREAMS input\n
  quit 1
end
# IRIX allocates the monitor stack with kmem_zalloc. Report the low
# zero-filled prefix after all commands, without writing a sentinel.
set $low=0
while $low<$rxbytes && *(unsigned int*)(($k | $rxbase)+$low)==0
  set $low=$low+4
end
printf "\nSTREAMS RX sp=%x base=%x size=%u low zero bytes=%u\n",$rxsp,$rxbase,$rxbytes,$low
if !$low || $low==$rxbytes
  echo Unexpected STREAMS stack contents\n
  quit 1
end
if $mode==6
  if $single!=3
    echo Missing delayed key echo\n
    quit 1
  end
  echo Single key echoed after 300 ticks\n
end
if $mode == 7
  disable $watchbp
  set $cartirqs=*(unsigned int*)($k | (unsigned long long)&ip64_cart_irqs)
  printf "\nCART interrupts=%u batches=%u idle=%u\n", $cartirqs, $batches, $idleirq
  if !$idleirq || !$cartirqs || $cartirqs != $batches || *(unsigned int*)($k | (unsigned long long)&n64_rx_drops)
    echo UART interrupt delivery or RX ring failed\n
    quit 1
  end
end
if $txstate != 2 || $line[$pos] || !$shellut || $shellut == $initut || *(unsigned int*)0xffffffffffffa014 != $shellut
  echo Incomplete terminal test or missing shell child\n
  quit 1
end
printf "\nShell UART bytes in=%u free pages=%u\n", $pos, *$freeptr
set $varused=*(unsigned int*)($k | (unsigned long long)&ip64_var_pages)
set $varlimit=*(unsigned int*)($k | (unsigned long long)&ip64_var_blocks)/8
printf "RAM disk pages in use=%u limit=%u\n", $varused, $varlimit
if $varused < 2 || $varused > $varlimit || ($mode == 7 && $varused == 2)
  echo Invalid backing store size for /var\n
  quit 1
end

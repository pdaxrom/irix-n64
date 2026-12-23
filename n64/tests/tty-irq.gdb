# Malta cannot assert IP3. Present the pending UART bit alongside a real
# clock interrupt, leaving the IRIX dispatcher and cart RX handler intact.
set $batches=0
set $idleirq=0
hbreak *($k | (unsigned long long)&intr)
set $irqbp=$bpnum
disable $irqbp
commands
 silent
 # Exercise the idle-stack path at least once with a blocked shell.
 if !*(unsigned int*)0xffffffffffffa018
   set $idleirq=$idleirq+1
 else
   if $batches == 1
     continue
   end
 end
 set *$ctl=0x8103
 set {unsigned int}0xffffffffbfd01004=$line[$pos]
 set $a3=$a3 | 0x800
 set $batches=$batches+1
 disable $irqbp
 continue
end

# Advance the emulated FIFO only after the driver reads the data register.
rwatch *(unsigned int*)0xffffffffbfd01004
set $watchbp=$bpnum
commands
 silent
 set $ch=$line[$pos]
 set $pos=$pos+1
 if $ch==13 || $ch==3 || $ch==4
   set $pending=0
   set *$ctl=0x102
 else
   set {unsigned int}0xffffffffbfd01004=$line[$pos]
 end
 continue
end

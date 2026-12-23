set $k=0xffffffff00000000
set $map=(unsigned int *)($k | (unsigned long long)&n64_memory)
set $record=(unsigned int *)0xffffffffa0000400
if $mode == 1 || $mode >= 5
  # With exactly 8 MiB of Malta RAM the RSP DMEM address is unmapped.
  set {unsigned int}0xffffffff80000318=0x800000
else
  set {unsigned int}0xffffffffa4000000=0x800000
  set {unsigned int}0xffffffff80000318=0x400000
end
if $mode == 2
  set {unsigned int}0xffffffffa4000000=0x400000
end
if $mode == 3
  set {unsigned int}($k | (unsigned long long)&n64_pda_load)=0x0000000d
end
set {unsigned int}0xffffffffbfd01000=2
set {unsigned int}0xffffffffbfd01030=0
if $mode == 4
  set {unsigned int}0xffffffffbfd01030=0x4e363443
  set {unsigned int}0xffffffffbfd01034=0x70402
  set {unsigned int}0xffffffffbfd01018=0
  set {unsigned int}0xffffffffbfd01000=0x102
  # The cart range falls in Malta ROM. Observe CPU writes at the accessor.
  set $lastctrl=0
  set $rearms=0
  hbreak *($k | (unsigned long long)&n64_uart_control)
  commands
    silent
    set $lastctrl=$a0
    if $a0 == 0x300
      set $rearms=$rearms+1
    end
    continue
  end
end
set {unsigned int}($limit-4)=0xa5a5a5a5
set {unsigned int}$limit=0xa5a5a5a5
set $stack=$k | (unsigned long long)&intstack
set {unsigned int}$stack=0x5a5a5a5a
set $ok=1
set $stage=0
set $irqs=0
set $injected=0
if $mode >= 5
  source ../n64/tests/mount.gdb
end
hbreak *($k | (unsigned long long)&n64_break_test)
commands
 silent
 if *(unsigned int*)($limit-4) != 0 || *(unsigned int*)$limit != 0xa5a5a5a5
   echo BSS boundary check failed\n
   set $ok=0
 end
 set $stage=1
 continue
end
hbreak *($k | (unsigned long long)&meminit)
commands
 silent
 if $stage != 1 || $sp < $stack || $sp >= $stack+8192
   echo Wrong stack or boot order at meminit\n
   set $ok=0
 end
 set $stage=2
 continue
end
hbreak *($k | (unsigned long long)&main)
commands
 silent
 if $stage != 2 || *(unsigned int*)0xffffffffffffa018 == 0 || *(unsigned char*)0xffffffffffffa03f != 1
   echo Missing sthread0 or invalid PDA state at main\n
   set $ok=0
 end
 if $sp < 0xffffffff80000000+$map[1]+4096 || $sp >= 0xffffffff80800000
   echo Invalid sthread0 stack\n
   set $ok=0
 end
 set $stage=3
 continue
end
hbreak *($k | (unsigned long long)&intr)
set $intrbp=$bpnum
commands
 silent
 if $stage != 3 || $sp < $stack || $sp >= $stack+8192 || *(unsigned char*)0xffffffffffffa03f != 2
   echo Wrong interrupt stack or early interrupt\n
   set $ok=0
 end
 set $irqs=$irqs+1
 # Let the 8 MiB guest cross the first one-second clock action.
 if $mode == 1 && *(unsigned int*)($k | (unsigned long long)&lbolt) >= 151
   enable $stopbp
 end
 # On the real SW1 interrupt, also simulate a pending CART line in
 # the saved Cause argument. Malta cannot assert the N64cart pin.
 if $mode == 4 && ($a3 & 0x100) && !$injected
   set {unsigned int}0xffffffffbfd01000=0x8102
   set $a3=$a3 | 0x800
   set $injected=1
 end
 continue
end
hbreak *($k | (unsigned long long)&n64_uart_write)
commands
 silent
 printf "%c", $a0
 continue
end
hbreak *($k | (unsigned long long)&n64_stop)
set $stopbp=$bpnum
if $mode == 1
  disable $stopbp
end
hbreak *($k | (unsigned long long)&n64_fatal_stop)
hbreak *($k | (unsigned long long)&n64_cache_stop)
continue
if $mode >= 6
  source ../n64/tests/user.gdb
end
# The Makefile requires the PASS marker even if the remote connection closes.
if *(unsigned short*)($k | (unsigned long long)&cputype) != 64 || *(unsigned int*)($k | (unsigned long long)&nedt) != 0
  echo Wrong IP64 board type or nonempty equipment table\n
  set $ok=0
end
if $mode == 4
  if *(unsigned int*)($k | (unsigned long long)&n64_irq_mask) != 0x801 || $lastctrl != 0x300 || ($sr & 0xff01) != 0x8901 || !$injected || $rearms != 2 || *(unsigned int*)($k | (unsigned long long)&ip64_cart_irqs) != 1
    echo CART mask or UART rearm failed\n
    printf "mask=%x ctrl=%x sr=%x caps=%x\n", *(unsigned int*)($k | (unsigned long long)&n64_irq_mask), $lastctrl, $sr, *(unsigned int*)($k | (unsigned long long)&n64_caps)
    set $ok=0
  end
else
  if *(unsigned int*)($k | (unsigned long long)&n64_irq_mask) != (($mode >= 5 ? 0x1000 : 0) | ($mode == 7 ? 0x801 : 0))
    echo Incorrect CART or pre-NMI interrupt mask\n
    set $ok=0
  end
end
if *(unsigned int*)$stack != 0x5a5a5a5a || !$stage
  echo BSS or stack guard failed\n
  set $ok=0
end
if $record[5] != 1
  echo BREAK did not return\n
  set $ok=0
end
if $mode == 3
  if $pc != ($k | (unsigned long long)&n64_fatal_stop) || $record[0] != 0x180 || ($record[1] & 124) != 36 || $record[2] != (unsigned int)(unsigned long long)&n64_pda_load
    echo Unexpected fault path\n
    set $ok=0
  end
else
  set $endpc=$k | (unsigned long long)&n64_stop
  if $mode == 5
    set $endpc=$k | (unsigned long long)&delay
  end
  if $mode >= 6
    set $endpc=$k | (unsigned long long)&cnread
  end
  if $pc != $endpc
    echo Incorrect halt address\n
    set $ok=0
  end
end
if $mode == 2
  if $map[4] != 0 || $record[0] != 0x180 || $record[6] != 0
    echo Invalid handoff was accepted\n
    set $ok=0
  end
end
if $mode < 2 || $mode >= 4
  if $record[0] != 0 || ($record[1] & 124) != 8 || $record[3] != 0xffffa000 || $record[6] != 0
    echo Missing TLB load exception or incomplete refill\n
    set $ok=0
  end
  set $first=($limit - 0xffffffff80000000 + 4095) & ~4095
  if $map[0] != $first || $map[1] != (($first+4096) & ~8191) || $map[2] != $stack-0xffffffff80000000 || $map[3] != $map[2]+8192 || $map[4] != 0x7d8000 || $map[5] != 2008-($map[1]/4096)-1
    echo Incorrect page map\n
    set $ok=0
  end
  if *(unsigned int*)($k | (unsigned long long)&physmem) != 2008 || *(unsigned int*)($k | (unsigned long long)&maxclick) != 2007
    echo IRIX page count mismatch\n
    set $ok=0
  end
  if *(unsigned int*)0xffffffffa07d8000 != 0x08470847 || *(unsigned int*)0xffffffffa07ffd7c != 0x08470847
    echo Framebuffer border overwritten\n
    set $ok=0
  end
  if *(unsigned int*)($k | (unsigned long long)&icache_size) != 16384 || *(unsigned int*)($k | (unsigned long long)&dcache_size) != 8192
    echo IRIX cache geometry mismatch\n
    set $ok=0
  end
  if *(unsigned int*)(($k | (unsigned long long)&pdaindr)+4) != (0x80000000 + $map[1])
    echo Wrong IRIX PDA pointer\n
    set $ok=0
  end
  set $total=*(unsigned int*)($k | (unsigned long long)&maxmem)
  set $free=*(unsigned int*)($k | (unsigned long long)&ip64_free_pages)
  set $page=*(unsigned int*)($k | (unsigned long long)&ip64_vm_probe)
  set $ticks=*(unsigned int*)($k | (unsigned long long)&lbolt)
  set $timers=*(unsigned int*)($k | (unsigned long long)&ip64_compare_irqs)
  set $soft=*(unsigned int*)($k | (unsigned long long)&ip64_soft_irqs)
  if $stage != 3 || *(unsigned int*)($k | (unsigned long long)&ip64_main_ready) != 1 || !$free || $free > $total || $total > $map[5]
    echo VM or main initialization failed\n
    set $ok=0
  end
  if ($mode < 5 && ($page < 0xc0000000 || ($page & 4095) || $page >= 0xff800000)) || ($mode >= 5 && $page) || *(unsigned char*)0xffffffffffffa03f != 1
    echo K2 allocation or return to kernel stack failed\n
    set $ok=0
  end
  if ($sr & 0xff07) != (0x8101 | *(unsigned int*)($k | (unsigned long long)&n64_irq_mask)) || $irqs < 2 || $timers < 2 || !$soft || $ticks < 2 || ($mode == 1 && $ticks < 152) || ($cause & 0x100)
    echo Count or softclock dispatch failed\n
    set $ok=0
  end
  set $state=*(unsigned int*)($k | (unsigned long long)&ip64_mount_state)
  set $remaining=*(unsigned int*)($k | (unsigned long long)&ip64_mount_free)
  set $root=*(unsigned int*)($k | (unsigned long long)&rootdir)
  set $disk=*(unsigned int*)($k | (unsigned long long)&rootdev)
  set $bytes=*(unsigned int*)($k | (unsigned long long)&ip64_root_bytes)
  if !*(unsigned int*)($k | (unsigned long long)&hwgraph_initted) || $disk == 0xffffffff || !$remaining || $remaining > $free
    echo Invalid hwgraph device or page count\n
    set $ok=0
  end
  if $mode >= 5
    if !$hwreads
      echo Missing /hw directory I/O\n
      set $ok=0
    end
    printf "Flash reads during /hw mount=%u\n", $hwreads
    if *(unsigned int*)($k | (unsigned long long)&fasthz) != 1000
      echo Invalid fast timer frequency\n
      set $ok=0
    end
    set $fast=*(unsigned int*)($k | (unsigned long long)&ip64_fast_ticks)
    if $mode == 5
      set $data=(unsigned char*)($k | (unsigned long long)&ip64_probe_data)
      if $sleeps != 3 || $ticks < $waitstart+200
        echo Process zero did not resume after sleeping\n
        set $ok=0
      end
      if *(unsigned int*)$data != 0x49503634 || $data[4] != 10 || $data[5] != 0
        echo EFS file readback failed\n
        set $ok=0
      end
    end
    if $state != ($mode == 5 ? 3 : 5) || !$root || !$hwgfs || $bytes != ($mode == 5 ? 1048576 : 4194304) || $workers != 15 || !$fast
      echo EFS, hwgfs or kernel thread startup failed\n
      set $ok=0
    end
    printf "p0 workers=%x disk=%x rootdir=%x reads=%u block_io=%u fast=%u free=%u\n", $workers, $disk, $root, $reads, $block_io, $fast, $remaining
  else
    if $state != 1 || $root || $bytes
      echo Missing image should stop before vfs_mountroot\n
      set $ok=0
    end
  end
  printf "main K2=%x early=%u maxmem=%u free=%u Count=%u SW1=%u lbolt=%u\n", $page, $map[5], $total, $free, $timers, $soft, $ticks
else
  if $stage != 1 || $irqs || *(unsigned int*)($k | (unsigned long long)&ip64_main_ready)
    echo Failed boot entered VM or enabled interrupts\n
    set $ok=0
  end
end
if $ok
  printf "PASS case %u\n", $mode
else
  x/6wx $map
  x/9wx $record
end
monitor quit

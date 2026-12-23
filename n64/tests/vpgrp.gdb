# First group created by init. Reconstruct the queue from the o32 table
# layout independently of the saved register used to pass it to lookup.
thbreak *($k | (unsigned long long)&vpgrp_create_local)
continue
expect-kernel vpgrp_create_local
set $grouput=*(unsigned int*)0xffffffffffffa014
set $pgid=(unsigned int)$a0
set $tab=*(unsigned int*)($k | (unsigned long long)&vpgrptab)
set $entries=*(unsigned int*)($k | (unsigned long long)&vpgrptabsz)
set $queue=$tab + 64 * ($pgid % $entries)
set $kpte=*(unsigned int*)0xffffffffffffa204
if $pgid != 2 || ($queue & 63) || ($kpte & 63) != 31
  printf "Unexpected group=%u queue=%x stackpte=%x\n", $pgid, $queue, $kpte
  quit 1
end
# Other threads can take unrelated locks while init is preempted.
thbreak *($k | (unsigned long long)&mrupdatef) if *(unsigned int*)0xffffffffffffa014 == $grouput
continue
expect-kernel mrupdatef
set $groupsp=$sp
if (unsigned int)$a0 != $queue+8 || (unsigned int)$s2 != $queue
  printf "Incorrect group lock or queue: ra=%08x lock=%08x s2=%08x queue=%08x\n", $ra, $a0, $s2, $queue
  quit 1
end
# Check the MIPSpro frame before accessing the saved s2 slot.
if *(unsigned int*)$pc != 0x27bdffc8 || *(unsigned int*)($pc+12) != 0xafb20020
  echo Review mrupdatef frame layout\n
  quit 1
end
# Stop immediately after the verified store. A timer interrupt can call
# splhi with the same curuthread while using the interrupt stack.
set $aftersave=$pc+16
thbreak *$aftersave if *(unsigned int*)0xffffffffffffa014 == $grouput
continue
set $slot=(unsigned int*)($sp+32)
if $pc != $aftersave || $sp+56 != $groupsp || *$slot != $queue
  printf "Incorrect mrupdatef saved s2: pc=%x sp=%x entry=%x saved=%x queue=%x\n", $pc, $sp, $groupsp, *$slot, $queue
  quit 1
end
printf "VPGRP pgid=%u queue=%08x slot=%08x stackpte=%08x\n", $pgid, $queue, $slot, $kpte
thbreak *($k | (unsigned long long)&vpgrp_qlookup_locked) if *(unsigned int*)0xffffffffffffa014 == $grouput
continue
expect-kernel vpgrp_qlookup_locked
if (unsigned int)$a0 != $queue || (unsigned int)$s2 != $queue || $a1 != $pgid || $sp != $groupsp
  echo Queue or caller frame changed across mrlock\n
  quit 1
end

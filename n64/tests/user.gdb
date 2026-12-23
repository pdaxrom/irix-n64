# Entered at sd_init after the common EFS boot checks. Each stop must be
# reached by the guest. Keep kernel pointers sign extended for QEMU.
define expect-kernel
  if $pc != ($k | (unsigned long long)&$arg0)
    printf "Unexpected kernel PC %lx\n", $pc
    quit 1
  end
end
# Userspace must run with PIF pre-NMI (0x1000) enabled in both UART modes.
define check-user
  if $pc != $arg0 || ($sr & 0xff1f) != ($mode == 7 ? 0x9911 : 0x9111)
    printf "Unexpected user PC %lx or Status %x\n", $pc, $sr
    quit 1
  end
end
expect-kernel sd_init
if $a0 != 1 || !$hwgfs || *(unsigned int*)($k | (unsigned long long)&ip64_mount_state) != 3
  echo Invalid p0 at sd_init\n
  quit 1
end
disable $intrbp
thbreak *($k | (unsigned long long)&newproc)
continue
expect-kernel newproc
if *(unsigned int*)($k | (unsigned long long)&ip64_mount_state) != 4
  echo Missing sd_init completion\n
  quit 1
end
# Cross-check the single IP64 node counter at the PID 1 snapshot.
thbreak *($k | (unsigned long long)&ip64_root_report)
continue
expect-kernel ip64_root_report
set $node=$k | *(unsigned int*)($k | (unsigned long long)&Nodepdaindr)
set $freeptr=(unsigned int*)($node+0x3a4)
if $a0 != 5 || *$freeptr != $a1
  printf "Wrong PID 1 state %u or NODE_FREEMEM %u vs %u\n", $a0, *$freeptr, $a1
  monitor quit
  quit 1
end
thbreak *($k | (unsigned long long)&proc1)
continue
expect-kernel proc1
set $initut=*(unsigned int*)0xffffffffffffa014
if !$initut || *(unsigned int*)($k | (unsigned long long)&ip64_init_pid) != 1
  echo Missing PID 1\n
  quit 1
end
thbreak *0x10000000
continue
check-user 0x10000000
thbreak *($k | (unsigned long long)&exece)
continue
expect-kernel exece
thbreak *($k | (unsigned long long)&elfexec)
continue
expect-kernel elfexec
# Stop after the installed init's first instruction, lw a0,0(sp).
set $after=$initentry+4
thbreak *$after
continue
check-user $after
set $name=*(unsigned int*)($sp+4)
if *(unsigned int*)$initentry != 0x8fa40000 || $a0 != 1 || *(unsigned int*)$sp != 1 || !$_streq((char*)$name, "/etc/init")
  echo Wrong init entry instruction or initial stack\n
  quit 1
end
printf "PID 1 entry=%x sr=%x argc=%d argv[0]=%s\n", $initentry, $sr, $a0, $name
if $mode == 8
  source ../n64/tests/init-fault.gdb
end
# The first syscall from this init is getpid. Check both sides of the trap.
thbreak *($k | (unsigned long long)&systrap)
continue
expect-kernel systrap
set $returnpc=$ra
if $v0 != 1020 || *(unsigned int*)0xffffffffffffa014 != $initut
  echo Wrong caller or syscall number\n
  quit 1
end
thbreak *($k | (unsigned long long)&getpid)
continue
expect-kernel getpid
thbreak *$returnpc
continue
check-user $returnpc
if $v0 != 1 || $a3
  echo getpid did not return 1\n
  quit 1
end
printf "User getpid()=%u pc=%x\n", $v0, $pc

source ../n64/tests/vpgrp.gdb
source ../n64/tests/tty.gdb

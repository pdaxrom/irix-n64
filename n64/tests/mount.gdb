source ../n64/tests/flash.gdb
set $workers=0
set $block_io=0
set $mount=0
set $pid0=0
set $hwgfs=0
# Check execution of the worker entry points, not just sthread_create.
hbreak *($k | (unsigned long long)&pdflushdaemon)
commands
 silent
 set $workers=$workers | 1
 continue
end
hbreak *($k | (unsigned long long)&do_unmount)
commands
 silent
 set $workers=$workers | 2
 continue
end
hbreak *($k | (unsigned long long)&async_call_daemon)
commands
 silent
 set $workers=$workers | 4
 continue
end
hbreak *($k | (unsigned long long)&sched)
commands
 silent
 set $workers=$workers | 8
 continue
end
hbreak *($k | (unsigned long long)&vfs_mountroot)
commands
 silent
 set $mount=1
 continue
end
hbreak *($k | (unsigned long long)&iprdstrategy)
commands
 silent
 set $block_io=$block_io+1
 continue
end
hbreak *($k | (unsigned long long)&p0)
commands
 silent
 if $mount != 1 || !$block_io || *(unsigned int*)($k | (unsigned long long)&ip64_mount_state) != 2
   echo Missing EFS mount before p0\n
   set $ok=0
 end
 set $pid0=1
 continue
end
hbreak *($k | (unsigned long long)&vfs_mounthwgfs)
commands
 silent
 set $hwgfs=$pid0
 continue
end
hbreak *($k | (unsigned long long)&sd_init)
# Observe process zero waking up twice on the EFS fixture.
hbreak *($k | (unsigned long long)&delay)
set $delaybp=$bpnum
disable $delaybp
commands
 silent
 if *(unsigned int*)0xffffffffffffa018 != $waiter
   continue
 end
 set $sleeps=$sleeps+1
 if $sleeps < 3
   continue
 end
end
hbreak *($k | (unsigned long long)&ip64_wait_for_init)
commands
 silent
 set $waiter=*(unsigned int*)0xffffffffffffa018
 set $waitstart=*(unsigned int*)($k | (unsigned long long)&lbolt)
 set $sleeps=0
 disable $intrbp
 enable $delaybp
 continue
end

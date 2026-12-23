# Malta has no N64cart SPI engine. Return firmware size and serve reads
# from the host fixture at the two flash operations below the ROMFS reader.
set {unsigned int}0xffffffffbfd01030=0x4e363443
set {unsigned int}0xffffffffbfd01034=($mode == 7 ? 0x60402 : 0x402)
set $reads=0
set $hwreads=0
# Speed up the normal IRIX delayed writes in the IRQ test. The polling
# test runs with the unmodified kernel defaults.
if $mode == 7
  set {unsigned int}($k | (unsigned long long)&autoup)=1
  set {unsigned int}($k | (unsigned long long)&bdflushr)=1
  set {unsigned int}($k | (unsigned long long)&vfs_syncr)=1
end
set {unsigned int}($k | (unsigned long long)&ip64_flash_info)=0x03e00008
set {unsigned int}(($k | (unsigned long long)&ip64_flash_info)+4)=0
set {unsigned int}($k | (unsigned long long)&ip64_flash_read)=0x03e00008
set {unsigned int}(($k | (unsigned long long)&ip64_flash_read)+4)=0
hbreak *($k | (unsigned long long)&ip64_flash_info)
commands
 silent
 set {unsigned int}$a0=0x12345
 if $mode == 5
   set {char[7]}($k | (unsigned long long)&ip64_probe_path)="/probe"
 end
 set $v0=0x800000
 continue
end
hbreak *($k | (unsigned long long)&ip64_flash_read)
commands
 silent
 set $v0=0
 if $a0 < 0x800000 && $a2 <= 0x800000-$a0 && $a2 > 0
   # EFS maps multi-page buffers in K2. GDB cannot take a guest TLB miss.
   set $src=$a0
   set $dst=$a1
   set $left=$a2
   if $hwgfs && *(unsigned int*)($k | (unsigned long long)&ip64_mount_state) == 2
     if $dst >= 0xffffffffffffc000 && $dst < 0xffffffffffffd000
       echo Unexpected flash transfer to process zero stack during /hw mount\n
       quit 1
     end
     set $hwreads=$hwreads+1
   end
   while $left
     set $addr=$dst
     set $n=$left
     if $dst >= 0xffffffffc0000000 && $dst < 0xffffffffe0000000
       set $pt=(unsigned int*)($k|*(unsigned int*)($k | (unsigned long long)&kptbl))
       set $pte=$pt[($dst-0xffffffffc0000000)>>12]
       set $off=$dst & 4095
       if !($pte & 0x40000000) || ($pte & 0x03ffffc0) >= 0x20000
         echo Invalid EFS buffer PTE\n
         quit 1
       end
       set $addr=0xffffffff80000000+(($pte & 0x03ffffc0)<<6)+$off
       if $n > 4096-$off
         set $n=4096-$off
       end
     end
     if $mode >= 6
       restore user.bin binary ($addr-$src) $src ($src+$n)
     else
       restore flash.bin binary ($addr-$src) $src ($src+$n)
     end
     set $src=$src+$n
     set $dst=$dst+$n
     set $left=$left-$n
   end
   set $reads=$reads+1
   set $v0=1
 end
 continue
end

# Select the 6.5 hinv CLI, inventory tables, filter and lookup logic.
# The platform-specific formatter replaces the SGI SCSI and Everest walkers.
/^#include <diskinvent.h>/d
s/-v -m -s -c class -t type -d dev -u unit -a file/-v -s -f -c class -t type -d dev -u unit/
/^#include <sys\/sysmp.h>/,/^#include <sys\/EVEREST\/diagval_strs.i>/c\
#include "hx.h"
/^static evcfginfo_t /,/^char \*classes\[\] = {/c\
char *classes[] = {
/"qic",/,/"dsp",/c\
 "uart", INV_SERIAL,HX_UART, "sd",INV_DISK,HX_SD, "spi",INV_BUS,HX_SPI,\
 "framebuffer",INV_GRAPHICS,HX_FB, "pcm",INV_AUDIO,HX_PCM,\
 "ps2",INV_MISC,INV_MISC_PCKM,"ethernet",INV_NETWORK,INV_NET_ETHER,
/"cdsio",/,/"xthd",/c\
 "te",INV_NETWORK,INV_NET_ETHER,HX_TE, "fb",INV_GRAPHICS,HX_FB,ALL,\
 "sd",INV_DISK,HX_SD,ALL,"pcm",INV_AUDIO,HX_PCM,ALL,
/^static void cpu_display/,/^int found_item = 0;/c\
#include "display.h"\
int found_item = 0;
/if (sa->class == INV_DISK/,/^[[:space:]]*}/d
/^[[:space:]]*verbose_info(sa->class);/d
/^[[:space:]]*if (verbose)$/d
/^\/\* When displaying all, do these classes first/,/^lookup_class(names, arg)/c\
int lookup_class(names, arg)
/^#ifdef[[:space:]]*SGAUX_GETNGFXBDS/,/^#endif/d
s/fvsc:t:d:u:ga:m/fvsc:t:d:u:/
/case 'a':/,/mfg++;/d
/if (mfg) {/,/get_extended_info();/d
/exit(!search_for_item(\&sa));/,$c\
 exit(!search_for_item(\&sa));\
}

/* Read exactly the N64 byte order at the save SRAM PI address. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "bootenv.h"
#ifdef BOOTENV_HOST_TEST
#include <core/bootenv.h>
#endif
static struct ip64_bootenv sram;
static unsigned reads;
static unsigned read_word(unsigned);
#define IP64_ENV_READ(i) read_word(i)
#include "../ip64/bootenv.c"

static unsigned read_word(unsigned i)
{
    assert(i < sizeof(sram) / 4);
    ++reads;
    return be32((unsigned char *)&sram + 4*i);
}
static void put32(unsigned char *p, unsigned value)
{
    p[0] = value >> 24;
    p[1] = value >> 16;
    p[2] = value >> 8;
    p[3] = value;
}
static char *load(const char *data, unsigned len)
{
    assert(len <= sizeof(sram.payload));
    memcpy(sram.magic, IP64_ENV_MAGIC, 8);
    memcpy(sram.payload, data, len);
    put32(sram.length_be, len);
    put32(sram.crc32_be, ip64_env_crc32(sram.payload, len));
    return ip64_read_bootenv();
}
#define LOAD(s) load(s, sizeof(s))

int main(void)
{
    char data[111];
    assert(!ip64_read_bootenv() && reads == 2);
    reads = 0;
    assert(!strcmp(LOAD("kernname=/unix\0"), "kernname=/unix"));
    assert(reads == 128 && ip64_environ[0] && !ip64_environ[1]);
    assert(be32(sram.length_be) == 16 && be32(sram.crc32_be) == 0x2544d122u);
    sram.payload[12] ^= 1;
    assert(!ip64_read_bootenv() && !ip64_environ[0]);
    assert(!strcmp(LOAD("other=1\0Kernname=/unix.ip64\0"), "kernname=/unix.ip64"));
    assert(!strcmp(LOAD("videotiming=640x480\0kernname=/unix\0"), "kernname=/unix"));
    assert(!strcmp(ip64_environ[1], "videotiming=640x480") && !ip64_environ[2]);
    assert(!strcmp(LOAD("videotiming=320x240\0"), "videotiming=320x240"));
    assert(!ip64_environ[1]);
    assert(!LOAD("videotiming=320x240\0videotiming=640x480\0"));
    assert(!strcmp(LOAD("kernname=/unix\0videotiming=640x480\0videodepth=32\0"), "kernname=/unix"));
    assert(be32(sram.length_be) == 50 && be32(sram.crc32_be) == 0xbbe283fcu);
    assert(!strcmp(ip64_environ[2], "videodepth=32") && !ip64_environ[3]);
    assert(!strcmp(LOAD("videodepth=16\0"), "videodepth=16") && !ip64_environ[1]);
    assert(!strcmp(LOAD("videodepth=32\0videotiming=320x240\0"), "videotiming=320x240"));
    assert(!strcmp(ip64_environ[1], "videodepth=32") && !ip64_environ[2]);
    assert(!LOAD("videodepth=32\0videodepth=16\0"));
    assert(!strcmp(LOAD("root=romfs://dev/cc.efs\0"), "root=romfs://dev/cc.efs"));
    assert(!LOAD("root=romfs://a\0root=romfs://b\0"));
    assert(!LOAD("root=\0"));
    assert(!strcmp(LOAD("rootrw=1\0"), "rootrw=1"));
    assert(!LOAD("rootrw=10\0"));
    assert(!LOAD("root=romfs://\0"));
    assert(!strcmp(LOAD("rootrw=1\0root=romfs://dev/sdk.efs\0videotiming=320x240\0"
                        "videodepth=16\0kernname=/unix\0"), "kernname=/unix"));
    assert(!strcmp(ip64_environ[3],"root=romfs://dev/sdk.efs"));
    assert(!strcmp(ip64_environ[4],"rootrw=1") && !ip64_environ[5]);
    assert(!strcmp(LOAD("initstate=s\0"), "initstate=s") && !ip64_environ[1]);
    assert(!strcmp(LOAD("initstate=2\0"), "initstate=2") && !ip64_environ[1]);
    assert(!LOAD("initstate=s\0initstate=2\0"));
    assert(!LOAD("initstate=\0initstate=s\0"));
    assert(!LOAD("initstate=0\0"));
    assert(!LOAD("initstate=6\0"));
    assert(!LOAD("initstate=s2\0"));
    assert(!strcmp(LOAD("root=romfs://sdk.efs\0initstate=bad\0"), "root=romfs://sdk.efs"));
    assert(!ip64_environ[1]);
    assert(!strcmp(LOAD("initstate=s\0rootrw=0\0root=romfs://sdk.efs\0"
                        "videotiming=640x480\0videodepth=16\0kernname=/unix\0"), "kernname=/unix"));
    assert(!strcmp(ip64_environ[5],"initstate=s") && !ip64_environ[6]);
    assert(!strcmp(LOAD("usbmode=device\0"), "usbmode=device"));
    assert(!strcmp(LOAD("usbmode=host\0"), "usbmode=host"));
    assert(!strcmp(LOAD("usbmode=off\0"), "usbmode=off"));
    assert(!LOAD("usbmode=hostile\0"));
    assert(!LOAD("usbmode= host\0"));
    assert(!LOAD("usbmode=host\0usbmode=off\0"));
    assert(!LOAD("usbmode=\0usbmode=host\0"));
    assert(!strcmp(LOAD("usbmode=bad\0root=romfs://sdk.efs\0"), "root=romfs://sdk.efs"));
    assert(!ip64_environ[1]);
    assert(!strcmp(LOAD("usbmode=host\0initstate=s\0rootrw=1\0root=romfs://sdk.efs\0"
                        "videotiming=320x240\0videodepth=16\0kernname=/unix\0"), "kernname=/unix"));
    assert(!strcmp(ip64_environ[6],"usbmode=host") && !ip64_environ[7]);
    assert(LOAD("rootatime=1\0usbmode=host\0initstate=s\0rootrw=1\0root=romfs://sdk.efs\0"
                "videotiming=320x240\0videodepth=16\0kernname=/unix\0"));
    assert(!strcmp(ip64_environ[7],"rootatime=1") && !ip64_environ[8]);
    assert(!strcmp(LOAD("rootatime=0\0"), "rootatime=0"));
    assert(!LOAD("rootatime=0\0rootatime=1\0"));
    assert(!LOAD("rootatime=10\0"));
    assert(!LOAD("rootrw=0\0rootrw=1\0"));
    put32(sram.length_be, 0xffffffffu);
    assert(!ip64_read_bootenv());
    assert(!LOAD("kernname=/unix"));
    assert(!LOAD("kernname=/unix\0Kernname=/unix\0"));
    assert(!LOAD("kernname=/unix\0\0other=1\0"));
    assert(!LOAD("kernname=/unix\0bad\0"));
    assert(!LOAD("kernname=/unix\n\0"));
    assert(!LOAD("kernname=irix.z64\0"));
    assert(!LOAD("root=/dev/root\0"));
    assert(!strcmp(LOAD("root=/hw/disk/usb0p12\0usbmode=host\0"), "root=/hw/disk/usb0p12"));
    assert(!LOAD("root=/hw/disk/usb0p0\0"));
    assert(!LOAD("root=/hw/disk/usb0p2/..\0"));
    assert(!LOAD("root=/hw/rdisk/usb0p2\0"));
    assert(!LOAD("root=/hw/disk/usb0\0"));
    assert(!strcmp(LOAD("rootwait\0"), "rootwait=forever"));
    assert(!strcmp(LOAD("rootwait=\0"), "rootwait=forever"));
    assert(!strcmp(LOAD("rootwait=0\0"), "rootwait=0"));
    assert(!strcmp(LOAD("rootdelay=2\0rootwait=60\0"), "rootdelay=2"));
    assert(!strcmp(ip64_environ[1], "rootwait=60") && !ip64_environ[2]);
    assert(!LOAD("rootdelay=\0"));
    assert(!LOAD("rootdelay=-1\0"));
    assert(!LOAD("rootwait=1s\0"));
    assert(!LOAD("rootwait=00 1\0"));
    assert(!LOAD("rootdelay=10000000\0"));
    assert(!LOAD("rootwait=0\0rootwait\0"));
    assert(!LOAD("rootdelay=2\0rootdelay=0\0"));
    assert(LOAD("rootatime=1\0usbmode=host\0initstate=2\0rootrw=1\0root=/hw/disk/usb0p2\0"
                "videodepth=16\0videotiming=320x240\0kernname=/unix\0rootdelay=1\0rootwait=\0"));
    assert(!strcmp(ip64_environ[9], "rootwait=forever") && !ip64_environ[10]);
    memset(data, 'x', sizeof(data));
    memcpy(data, "kernname=/unix", 14);
    data[108] = data[109] = data[110] = 0;
    assert(load(data, 110));
    data[108] = 'x';
    assert(!load(data, sizeof(data)));
#ifdef BOOTENV_HOST_TEST
    bootenv_list_t vars;
    bootenv_init(&vars);
    assert(bootenv_set_var(&vars,-1,"root","romfs://dev/sdk.efs",NULL,0));
    assert(bootenv_set_var(&vars,-1,"rootrw","1",NULL,0));
    assert(bootenv_set_var(&vars,-1,"initstate","s",NULL,0));
    assert(bootenv_set_var(&vars,-1,"usbmode","host",NULL,0));
    assert(bootenv_set_var(&vars,-1,"rootatime","1",NULL,0));
    assert(bootenv_encode_block(&vars,(unsigned char *)&sram,NULL,NULL));
    assert(!strcmp(ip64_read_bootenv(),"root=romfs://dev/sdk.efs"));
    assert(!strcmp(ip64_environ[1],"rootrw=1"));
    assert(!strcmp(ip64_environ[2],"initstate=s"));
    assert(!strcmp(ip64_environ[3],"usbmode=host"));
    assert(!strcmp(ip64_environ[4],"rootatime=1") && !ip64_environ[5]);
    assert(bootenv_set_var(&vars,0,"root","/hw/disk/usb0p2",NULL,0));
    assert(bootenv_set_var(&vars,-1,"rootdelay","3",NULL,0));
    assert(bootenv_set_var(&vars,-1,"rootwait","",NULL,0));
    assert(bootenv_encode_block(&vars,(unsigned char *)&sram,NULL,NULL));
    assert(!strcmp(ip64_read_bootenv(),"root=/hw/disk/usb0p2"));
    assert(!strcmp(ip64_environ[5],"rootdelay=3"));
    assert(!strcmp(ip64_environ[6],"rootwait=forever") && !ip64_environ[7]);
    puts("PASS N64cart manager root, rootrw, rootatime, initstate and usbmode SRAM encoding");
#endif
    puts("PASS IP64 SRAM record, CRC, bounds, option allowlist and fallback");
}

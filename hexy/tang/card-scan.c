/* RAM-only reader. Emit a CRC for each MiB of FAT16 and (optionally) EFS. */
#include "../ip63/spi.c"
#include "protocol.h"
#include "crc32_table.h"

static unsigned char buf[512] __attribute__((aligned(4)));
static void put(unsigned b)
{
    while (!(UART[0]&1)) {}
    UART[1]=b;
}
static void say(const char *s) { while (*s) put(*s++); }
static void hex(unsigned v)
{
    for(int i=28;i>=0;i-=4)put("0123456789abcdef"[(v>>i)&15]);
}
static int scan(unsigned lba,unsigned mb)
{
    while(mb--) {
        unsigned crc=~0u;
        for(unsigned n=0;n<2048;n++) {
            if (read_block(&card,lba+n,buf)) {
                say("READ ERROR ");hex(lba+n);say("\r\n");
                return 1;
            }
            for(unsigned j=0;j<512;++j)
                crc=(crc>>8)^crc32_table[(crc^buf[j])&255];
        }
        say("CRC ");hex(lba);put(' ');hex(~crc);put(' ');hex(retries);say("\r\n");
        lba+=2048;
    }
    return 0;
}
void sd_install_uart(void)
{
    unsigned ts=sd_ticks();
    while(sd_ticks()-ts<9600000u) {}
    if(ip63_disk(20)!=2097152 || start!=4196352 || card.sectors!=124735488)
        say("WRONG SD\r\n");
    else if(!scan(2048,16)
#ifdef FULL_ROOT
            && !scan(4196352,1024)
#endif
    ) say("CARD MATCH INPUT COMPLETE\r\n");
    say("IP63 SCAN END\r\n");
    while (!(UART[0]&1)) {}
    if(*(volatile unsigned *)0xbfc000f0u == HG_BIOS_ROM_TAG)
        ((void (*)(unsigned))0xbfc000f4u)(0x08000000u);
    for(;;){}
}

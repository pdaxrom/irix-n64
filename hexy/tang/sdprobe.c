/* Read-only SPI diagnostic, run in RAM while the system is in HG. */
#include "../ip63/spi.c"
#include "protocol.h"

static unsigned char data[512] __attribute__((aligned(4)));
static void say(const char *s) {
    while (*s) {
        while (!(UART[0]&1)) {}
        UART[1] = *s++;
    }
}
static void hex(unsigned v) {
    char buf[9];
    for (unsigned i=0; i<8; ++i)
        buf[i] = "0123456789abcdef"[(v >> (28-i*4))&15];
    buf[8]=0;
    say(buf);
}
static void result(int e) {
    say(" status="); hex(e); say(" cmd="); hex(sd_last_command);
    say(" r1="); hex(sd_last_response); say(" token="); hex(sd_last_token);
    say("\r\n");
}
void sd_install_uart(void) {
    unsigned ts=sd_ticks();
    while(sd_ticks()-ts<9600000u) {}
    say("IP63 READ TEST spi="); hex(SPI[3]); say(" burst="); hex(SPI[6]);
    say(" Hz="); hex(SPI[7]); say("\r\n");
    for(unsigned trial=0;trial<4;trial++) {
        SPI[0]=0x101;
        SPI[2]=119u << trial;
        sd_select(0);
        sd_transfer(255);
        sd_select(1);
        unsigned n=0, idle=0;
        while(n<1024 && idle<16) {
            int b=sd_transfer(255);
            if(n<8){hex(b);say(" ");}
            ++n;
            idle=(b==255)?idle+1:0;
        }
        release(0);
        say(" drained=");hex(n);say(" ");
        say("idle ");hex(sd_transfer(255));
        int e=sd_initialize(&card);
        result(e);
        if(!e) {
            say("capacity ");hex(card.sectors);say("\r\n");
            if (card.sectors != 124735488) break;
            for (unsigned div=3; div<=15; div=2*div+1) {
                if(div==3 && SPI[7]!=12000000)continue;
                SPI[2]=div;
                say("div ");hex(div);
                unsigned crc=0;
                for(unsigned i=0; i<32; ++i) {
                    /* Measure this divisor only, without driver fallback. */
                    e=read_once(&card,4196352+6217+i,data);
                    if(e){say(" failed at ");hex(6217+i);break;}
                    for(unsigned j=0;j<512;j++)crc=sd_crc16(crc,data[j]);
                }
                say(" crc16=");hex(crc);
                result(e);
            }
            break;
        }
        unsigned start=sd_ticks();
        while(sd_ticks()-start<24000000u) {}
    }
    say("IP63 READ END\r\n");
    while (!(UART[0]&1)) {}
    if(*(volatile unsigned *)0xbfc000f0u == HG_BIOS_ROM_TAG)
        ((void (*)(unsigned))0xbfc000f4u)(0x08000000u);
    for(;;){}
}

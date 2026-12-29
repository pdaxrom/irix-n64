/* Read-only replay of a scheduling pause. Use the same byte transfer as
 * the IP63 kernel, but stop between observing BUSY and reading the clock. */
#include "../ip63/spi.c"
#include "protocol.h"

static unsigned delayed, old_status, new_status;
static unsigned delayed_sample(void)
{
    unsigned s = SPI[0];
    if (!delayed && (s & 2)) {
        unsigned t = sd_ticks();
        old_status = s;
        while (sd_ticks()-t < 2199148u) {}
        delayed = sd_ticks()-t;
    } else if (delayed && !new_status) {
        new_status = s;
    }
    return s;
}
#undef SPI_STATUS
#define SPI_STATUS() delayed_sample()
#define sd_transfer test_byte
#define late_ready replay_late
#include "../ip63/spi-byte.h"
#undef late_ready
#undef sd_transfer

static void put(unsigned c)
{
    while (!(UART[0]&1)) {}
    UART[1] = c;
}
static void say(const char *p) { while (*p) put(*p++); }
static void hex(unsigned n)
{
    for (int i=28; i>=0; i-=4) put("0123456789abcdef"[(n>>i)&15]);
}
static int replay(unsigned lba, unsigned expected, unsigned div)
{
    unsigned t, crc=0;
    int b, hi, lo;
    SPI[2] = div;
    delayed=old_status=new_status=replay_late=0;
    if (command(17,lba) != 0) return release(SD_RESPONSE);
    t=sd_ticks();
    do {
        b=test_byte(255);
        if (b==0xfe) break;
        if (b!=255 || sd_ticks()-t>=HEXY_CPU_HZ) return release(SD_RESPONSE);
    } while (1);
    for (unsigned i=0; i<512; ++i) {
        b=sd_transfer(255);
        if (b<0) return release(SD_TRANSPORT);
        crc=sd_crc16(crc,b);
    }
    hi=sd_transfer(255);
    lo=sd_transfer(255);
    int error=release(0);
    say("LBA "); hex(lba); say(" div "); hex(div); say(" wait "); hex(delayed);
    say(" old "); hex(old_status); say(" new "); hex(new_status);
    say(" late "); hex(replay_late); say(" crc16 "); hex(crc); say("\r\n");
    return error || hi<0 || lo<0 || crc!=((unsigned)hi<<8 | (unsigned)lo) ||
           crc!=expected || replay_late!=1 || !(old_status&2) || (new_status&14)!=4;
}
void sd_install_uart(void)
{
    unsigned ts=sd_ticks();
    while(sd_ticks()-ts<9600000u) {}
    if (ip63_disk(20)==2097152 && start==4196352 && card.sectors==124735488 &&
        !replay(4448096,0xd3e5,15) && !replay(4448420,0x109d,15) &&
        !replay(4373893,0x9e3f,15))
        say("LATE RX PASS\r\n");
    else say("REPLAY FAIL\r\n");
    say("IP63 REPLAY END\r\n");
    while (!(UART[0]&1)) {}
    if (*(volatile unsigned *)0xbfc000f0u == HG_BIOS_ROM_TAG)
        ((void (*)(unsigned))0xbfc000f4u)(0x08000000u);
    for (;;) {}
}

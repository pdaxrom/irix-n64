#include <sys/IP63.h>
#define UART ((volatile unsigned *)0xb0000000u)
unsigned ip63_write(const char *text, unsigned n)
{
    unsigned i;
#ifndef EARLY_ONLY
    extern void hx_console(const char *,unsigned);
    extern int ip63_video_private;
    if (!ip63_video_private) hx_console(text,n);
#endif
    for (i = 0; i < n; ++i) {
        while (!(UART[0] & 1)) {}
        UART[1] = (unsigned char)text[i];
    }
    return n;
}
#include "../n64/common/early-console.h"

#define K0 0x80000000u
#define K1 0xa0000000u
#define PAGE 4096u
#define PDAPAGE 0xffffa000u
extern char _end[];
#define REQUIRED_RAM IP63_RAM_BYTES
#define WORD(addr) (*(volatile unsigned *)(addr))

extern void ip63_exception(void);
extern void ip63_vectors_ready(void), ip63_break_test(void);
extern int ip63_tlb_init(void);
extern unsigned ip63_pda_load(unsigned);
extern int ip63_pda_check(unsigned);

#include "../n64/common/early-vector.h"

char *ip63_argv[2], *ip63_environ[65];
static char strings[16896];
static volatile unsigned bss_probe;
unsigned ip63_ram_pages;
static unsigned pda_addr;
extern unsigned ip63_cp0_ok(void);

static char *copy_arg(char **cursor, const char *src)
{
    char *start = *cursor;
    do {
        if (*cursor == strings + sizeof(strings)) return 0;
        *(*cursor)++ = *src;
    } while (*src++);
    uart_puts(start);
    uart_puts("\r\n");
    return start;
}

int ip63_boot(int argc, char **argv, char **env, unsigned reserved)
{
    volatile unsigned *info = (volatile unsigned *)0xa001fc00;
    volatile unsigned *pda;
    char *p = strings;
    unsigned i, lo;
    uart_puts("IP63 HexyCore O32 BE\r\n");
    if (argc != 1 || !argv || !argv[0] || argv[1] || !env || reserved ||
        bss_probe || !ip63_cp0_ok() || info[0] != 0x504d4158 ||
        info[1] != 1 || info[2] < 32 || info[3] != REQUIRED_RAM ||
        info[4] != 96000000 || info[5] != 48000000 ||
        WORD(0xb0030020) != 0x4d434302 || WORD(0xb0030024) != 8192) {
        uart_puts("IP63 handoff error\r\n");
        return 0;
    }
    ip63_argv[0] = copy_arg(&p, argv[0]);
    if (!ip63_argv[0]) return 0;
    for (i = 0; env[i]; ++i)
        if (i >= 64 || !(ip63_environ[i] = copy_arg(&p, env[i]))) return 0;
    UART[2] = 1;
    install_vector(0, (unsigned)ip63_exception);
    install_vector(0x180, (unsigned)ip63_exception);
    FAULT.break_seen = FAULT.pending_lo = 0;
    ip63_vectors_ready();
    if (!ip63_tlb_init()) { uart_puts("TLB readback failed\r\n"); return 0; }
    ip63_break_test();
    if (!FAULT.break_seen || FAULT.vector != 0x180) return 0;
    ip63_ram_pages = (info[3] - 512 * 1024) / PAGE;
    pda_addr = ((unsigned)_end + 8191) & ~8191u;
    pda = (volatile unsigned *)pda_addr;
    for (i = 0; i < PAGE / 4; ++i) pda[i] = 0;
    *pda = 0x49524958;
    lo = ((pda_addr - K0) >> 6) | 0x1f;
    FAULT.pending_lo = lo;
    if (ip63_pda_load(PDAPAGE) != *pda || FAULT.pending_lo || FAULT.vector ||
        !ip63_pda_check(lo)) { uart_puts("PDA refill failed\r\n"); return 0; }
    *pda = 0;
    uart_puts("CPU 96 MHz Count 48 MHz RAM 128 MiB TLB 32 pairs\r\nIP63 EARLY PASS\r\n");
    return 1;
}

/* BIOS clears all of BSS before calling the entry point. mlsetup must
 * leave the private argv, environment and PDA intact. */
unsigned ip63_early(char *begin, char *end) { return pda_addr; }
void
ip63_root_report(unsigned state, unsigned pages)
{
    if (state == 0) uart_puts("IRIX hwgraph: /hw/disk/root");
    if (state == 1) uart_puts("No EFS SD root");
    if (state == 2) uart_puts("EFS root mounted read-only");
    if (state == 3) uart_puts("IRIX p0: /hw mounted");
    if (state == 4) uart_puts("IRIX sd_init complete");
    if (state == 5) uart_puts("IRIX PID 1: starting icode");
    uart_puts(" free pages=");
    uart_hex(pages);
    uart_puts("\r\n");
}

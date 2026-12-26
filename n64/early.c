#include <sys/IP64.h>
#include <string.h>
#include "ip64/cart.h"
#include "ip64/bootenv.h"
#include "ip64/video.h"

static void
uart_puts(const char *s)
{
    unsigned len = 0;
    while (s[len]) ++len;
    n64_write(s, len);
}

static void
uart_hex(unsigned v)
{
    char buf[9];
    int i;
    buf[8] = 0;
    for (i = 7; i >= 0; --i) {
        buf[i] = "0123456789abcdef"[v & 15];
        v >>= 4;
    }
    uart_puts(buf);
}

/* Also usable before the IRIX console comes up. Never log inside SPI. */
void
ip64_io_report(const char *reason, unsigned addr, unsigned count, unsigned state)
{
    extern volatile unsigned ip64_cart_irqs;
    uart_puts("IP64 I/O ");
    uart_puts(reason);
    uart_puts(" addr="); uart_hex(addr);
    uart_puts(" count="); uart_hex(count);
    uart_puts(" status="); uart_hex(state);
    uart_puts(" cart="); uart_hex(ip64_cart_irqs);
    uart_puts("\r\n");
}

void
ip64_ssi_report(unsigned addr, unsigned pi, unsigned sr, unsigned ctrl)
{
    uart_puts("IP64 SSI snapshot addr="); uart_hex(addr);
    uart_puts(" pi="); uart_hex(pi);
    uart_puts(" sr="); uart_hex(sr);
    uart_puts(" ctrl="); uart_hex(ctrl);
    uart_puts("\r\n");
}

#define K0 0x80000000u
#define K1 0xa0000000u
#define PAGE 4096u
#define PDAPAGE 0xffffa000u
extern unsigned intstack[], intstacksize;
#define REQUIRED_RAM IP64_RDRAM_BYTES
#define WORD(addr) (*(volatile unsigned *)(addr))

extern void n64_exception(void), n64_cache_error(void);
extern void n64_vectors_ready(void), n64_break_test(void);
extern int n64_tlb_init(void);
extern unsigned n64_pda_load(unsigned);
extern int n64_pda_check(unsigned);

struct fault_record {
    unsigned vector, cause, epc, badva, status;
    unsigned break_seen, pending_lo, cacheerr, error_epc;
};
#define FAULT (*(volatile struct fault_record *)0xa0000400u)

/* Physical, half-open ranges. The first range also reserves
 * IPL flags, vectors, crash record, emergency stack and color padding. */
struct n64_map {
    unsigned kernel_end, pda, stack_low, stack_top, ram_end, available_pages;
};
struct n64_map n64_memory;
unsigned n64_ram_pages;
int ip64_usb_host;
const char *ip64_usb_root;

void
n64_vm_report(unsigned pages, unsigned ticks)
{
    uart_puts("IRIX main() K2 OK, lbolt=");
    uart_hex(ticks);
    uart_puts(" free pages=");
    uart_hex(pages);
    uart_puts("\r\n");
}

void
n64_report_fault(void)
{
    uart_puts("FAULT vector="); uart_hex(FAULT.vector);
    uart_puts(" cause="); uart_hex(FAULT.cause);
    uart_puts(" epc="); uart_hex(FAULT.epc);
    uart_puts(" badva="); uart_hex(FAULT.badva);
    uart_puts(" status="); uart_hex(FAULT.status);
    uart_puts("\r\n");
}

static void
install_vector(unsigned offset, unsigned target)
{
    volatile unsigned *v = (volatile unsigned *)(K1 + offset);
    v[0] = 0x3c1a0000u | (target >> 16);      /* lui k0, high */
    v[1] = 0x375a0000u | (target & 0xffffu);  /* ori k0, k0, low */
    v[2] = 0x03400008u;                       /* jr k0 */
    v[3] = 0x241b0000u | offset;             /* addiu k1, zero, vector */
}

static unsigned
ram_limit(void)
{
    /* libdragon IPL3 bootinfo in RSP DMEM, then the legacy IPL word.
     * Respect reduced limits instead of claiming the reserved top 256 KiB. */
    unsigned size = WORD(0xa4000000u);
    int i;
    for (i = 0; i < 2; ++i) {
        if ((size >= 0x3c0000 && size <= 0x400000) ||
            (size >= 0x7c0000 && size <= 0x800000))
            return size & ~(PAGE - 1);
        size = WORD(0xa0000318u);
    }
    return 0;
}

/* The VI must refresh RDRAM before the first save-area PI read. */
void
ip64_prepare(char *begin, char *end)
{
    volatile unsigned char *p = (volatile unsigned char *)begin;
    extern char *ip64_read_bootenv(void);
    while (p < (volatile unsigned char *)end)
        *p++ = 0;
    if (ram_limit() == REQUIRED_RAM) ip64_video_start();
    n64_cart_init();
    if (n64_caps) ip64_read_bootenv();
}

unsigned ip64_rcp_revision;

unsigned
n64_early(char *begin, char *end)
{
    extern char arg_videotiming[], arg_videodepth[], *ip64_environ[];
    extern char arg_usbmode[];
    int usb_off = !(n64_caps & CAP_USB) || !strcmp(arg_usbmode, "off");
    volatile unsigned *pda;
    unsigned i, capacity = ram_limit(), lo, handler = (unsigned)n64_exception;
    struct n64_map *map = &n64_memory;
    if (capacity == REQUIRED_RAM) {
        ip64_video_init(arg_videotiming, arg_videodepth);
        /* Enable the shared CPU line for AI even in progressive mode.
         * MI_VERSION is zero on the CPU-only Malta test machine, where
         * IP2 belongs to the PC interrupt controller. */
        ip64_rcp_revision = *(volatile unsigned *)0xa4300004u;
        if (ip64_rcp_revision) n64_irq_mask |= 0x0401;
    }
    uart_puts("IRIX 6.5.7m o32 IP64 (N64): mlsetup\r\n");
    if (n64_caps & CAP_TXBUF)
        uart_puts("N64cart UART firmware TX buffer\r\n");
    ip64_usb_host = !usb_off && !strcmp(arg_usbmode, "host");
    if (n64_caps & CAP_UART) {
        uart_puts(n64_caps & CAP_IRQ ? "IP64 UART=IRQ" : "IP64 UART=poll");
        if (ip64_usb_host) uart_puts(" USB=host\r\n");
        else uart_puts(usb_off ? " USB=off\r\n" : " USB=on\r\n");
    }
    install_vector(0, handler);
    install_vector(0x80, handler);
    install_vector(0x100, (unsigned)n64_cache_error | K1);
    install_vector(0x180, handler);
    install_vector(0x200, handler);
    FAULT.break_seen = FAULT.pending_lo = 0;
    n64_vectors_ready();
    uart_puts("VR4300 I=16K/32 D=8K/16 vectors ready\r\n");
    if (!n64_tlb_init()) {
        uart_puts("TLB readback failed\r\n");
        return 0;
    }
    n64_break_test();
    if (!FAULT.break_seen || FAULT.vector != 0x180) {
        uart_puts("BREAK test failed\r\n");
        return 0;
    }
    uart_puts("32 TLB pairs invalidated, BREAK returned\r\n");
    if (capacity != REQUIRED_RAM) {
        uart_puts("8 MiB Expansion Pak required, stopped\r\n");
        return 0;
    }
    for (i = 0; ip64_environ[i]; ++i) {
        uart_puts("IP64 SRAM "); uart_puts(ip64_environ[i]); uart_puts("\r\n");
    }
    uart_puts(ip64_fb_width == 640 ? "IP64 VI 640x480i" : "IP64 VI 320x240p");
    uart_puts(ip64_fb_depth == 32 ? " RGBA32\r\n" : " RGBA16\r\n");
    map->ram_end = ip64_fb_base;
    map->kernel_end = ((unsigned)end - K0 + PAGE - 1) & ~(PAGE - 1);
    /* Match the D-cache color of 0xffffa000 to avoid a synonym. */
    map->pda = (map->kernel_end + PAGE) & ~(2 * PAGE - 1);
    map->stack_low = (unsigned)intstack - K0;
    map->stack_top = map->stack_low + intstacksize;
    if (map->pda + PAGE >= map->ram_end || K0 + map->stack_top > (unsigned)begin) {
        uart_puts("Invalid RDRAM layout\r\n");
        return 0;
    }
    n64_ram_pages = map->ram_end / PAGE;
    map->available_pages = (map->ram_end - map->pda - PAGE) / PAGE;
    pda = (volatile unsigned *)(K0 + map->pda);
    for (i = 0; i < PAGE / sizeof(*pda); ++i)
        pda[i] = 0;
    *pda = 0x49524958u;
    /* EntryLo0 = PFN, C=3, D/V/G. Reserve slot zero for the IRIX PDA. */
    lo = (map->pda >> 6) | 0x1fu;
    FAULT.pending_lo = lo;
    if (n64_pda_load(PDAPAGE) != 0x49524958u || FAULT.pending_lo ||
        (FAULT.vector != 0 && FAULT.vector != 0x80) || !n64_pda_check(lo)) {
        uart_puts("PDA refill failed\r\n");
        return 0;
    }
    *pda = 0;
    uart_puts("PDA mapped at ffffa000, physical="); uart_hex(map->pda);
    uart_puts("\r\nRDRAM end="); uart_hex(capacity);
    uart_puts(" fb="); uart_hex(map->ram_end);
    uart_puts(" available pages="); uart_hex(map->available_pages);
    uart_puts("\r\n");
    uart_puts("Starting IRIX VM\r\n");
    {
        extern char arg_root[];
        const char *path = arg_root[0] ? arg_root : IP64_DEFAULT_ROOT;
        if (*path == '/') ip64_usb_root = path;
        uart_puts(path);
        if (ip64_usb_root) {
            if (n64_caps) ip64_rom_size = ip64_flash_info(&ip64_fw_size);
            uart_puts(" (USB partition)\r\n");
        } else if (n64_caps && ip64_root_probe_path(path)) {
            uart_puts(" bytes=");
            uart_hex(ip64_root_bytes);
            uart_puts("\r\n");
        } else uart_puts(" unavailable\r\n");
    }
    if (n64_caps & CAP_USB) {
        if (ip64_usb_host || usb_off)
            n64cart_usb_shutdown();
        else
            n64_usb_start();
    }
    n64_cart_arm();
    return (unsigned)pda;
}

void
ip64_root_report(unsigned state, unsigned pages)
{
    if (state == 0) uart_puts("IRIX hwgraph: /hw/disk/root");
    if (state == 1) uart_puts("No EFS cartridge root");
    if (state == 2) uart_puts("EFS root mounted read-only");
    if (state == 3) uart_puts("IRIX p0: /hw mounted");
    if (state == 4) uart_puts("IRIX sd_init complete");
    if (state == 5) uart_puts("IRIX PID 1: starting icode");
    uart_puts(" free pages=");
    uart_hex(pages);
    uart_puts("\r\n");
}

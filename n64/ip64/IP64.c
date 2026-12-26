/* IP64 is a single VR4300 with no SGI chipset, PROM or expansion bus. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cpu.h>
#include <sys/systm.h>
#include <sys/sbd.h>
#include <sys/immu.h>
#include <sys/pda.h>
#include <sys/fpu.h>
#include <sys/cmn_err.h>
#include <sys/errno.h>
#include <sys/syssgi.h>
#include <sys/ktime.h>
#include <sys/invent.h>
#include "cart.h"
#include "ip64invent.h"

short cputype = CPU_IP64;
int maxcpus = 1;
pdaindr_t pdaindr[1];
struct kmem_ioaddr kmem_ioaddr[] = { { 0, 0 } };
extern unsigned n64_ram_pages;
extern unsigned ip64_rcp_revision;
extern unsigned get_r4k_counter(void);
extern unsigned timer_freq, timer_unit, timer_high_unit, timer_maxsec;
#include "video.h"
#include "kdsp.h"

int cpu_isvalid(int n) { return n == 0; }
int cpuboard(void) { return CPU_IP64; }
int readadapters(uint type) { return 0; }

/* IP64 has no system ID PROM. All cartridges share the fixed system ID
 * 0x00000000. As on IP22, the first four bytes hold the ID and the rest
 * must be zero. IRIX get_host_id() also folds bytes 4, 6, 8 and 10 into
 * SI_HW_SERIAL, so clear the entire SGI_SYSID buffer in one operation. */
int getsysid(char *id)
{
    bzero(id, MAXSYSIDSIZE);
    return 0;
}

void fp_find(void) { private.p_fputype_word = get_fpc_irr(); }
void fp_init(void) { set_fpc_csr(0); }
void pg_setcachable(pde_t *p) { pg_setnoncohrnt(p); }
uint pte_cachebits(void) { return PG_NONCOHRNT; }
pfn_t pmem_getfirstclick(void) { return 0; }
pfn_t node_getfirstfree(cnodeid_t node) { return 0; }
pfn_t node_getmaxclick(cnodeid_t node) { return n64_ram_pages - 1; }
pfn_t setupbadmem(struct pfdat *p, pfn_t first, pfn_t last) { return 0; }
pfn_t szmem(pfn_t first, pfn_t cap)
{
    return cap && cap < n64_ram_pages ? cap : n64_ram_pages;
}
inst_t *get_except_norm(void)
{
    extern inst_t exception[];
    return exception;
}

/* IRIX uses half the CPU frequency for the Count register. */
#define COUNT_HZ 46875000U
int findcpufreq_raw(void) { return COUNT_HZ; }
int findcpufreq(void) { return (COUNT_HZ + 500000) / 1000000; }
time_t _get_timestamp(void) { return get_r4k_counter(); }
__int64_t absolute_rtc_current_time(void) { return get_r4k_counter(); }
__psint_t query_cyclecntr(uint *cycle)
{
    *cycle = 0;
    return 0; /* CP0 Count has no physical address for user mappings. */
}
void timestamp_init(void)
{
    timer_freq = timer_high_unit = COUNT_HZ;
    timer_unit = 1000000000U / COUNT_HZ;
    timer_maxsec = 0xffffffffU / COUNT_HZ;
}
void us_delay(uint us)
{
    while (us) {
        uint n = us > 1000000 ? 1000000 : us;
        uint ticks = (n * 375 + 7) / 8;
        uint start = get_r4k_counter();
        while ((uint)(get_r4k_counter() - start) < ticks)
            ;
        us -= n;
    }
}
void delay_calibrate(void) { timestamp_init(); }
void inittodr(time_t base) { settime(base, 0); }
void wtodc(void) {}
void chktimedrift(void) {}

/* The firmware owns the TX queue. There is no Zilog device node. */
/* cn passes kernel messages here without the STREAMS ONLCR conversion. */
void ducons_write(char *buf, int len)
{
    int i, start = 0;
    for (i = 0; i < len; ++i) {
        if (buf[i] != '\n' || (i && buf[i-1] == '\r')) continue;
        if (i > start) n64_write(buf + start, i - start);
        n64_write("\r\n", 2);
        start = i + 1;
    }
    if (len > start) n64_write(buf + start, len - start);
}
void ducons_flush(void) { flushbus(); }
void du_init(void) {}
long arcs_write(long fd, void *buf, long count, long *done)
{
    *done = count > 0 ? n64_write(buf, count) : 0;
    return *done == count ? 0 : EIO;
}
void dprintf(char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    icmn_err(CE_CONT, fmt, args);
    va_end(args);
}

/* Uniprocessor hooks and unsupported workstation services. */
void debug_stop_all_cpus(void *mask) {}
void da_flush_tlb(void) {}
void allowboot(void) {}
void enable_ithreads(void) {}

void ip64_devices_register(void)
{
    extern void ip64_input_register(void);
    ip64_input_register();
    if (ip64_rcp_revision) kdsp_register(&ip64_ai);
}

/* systeminfo(_MIPS_SI_PROCESSORS) walks the CPU inventory, including
 * when the native compiler driver determines its default ISA. */
void add_cpuboard(void)
{
    add_to_inventory(INV_PROCESSOR, INV_CPUCHIP, cpuid(), 0,
                     private.p_cputype_word);
    add_to_inventory(INV_PROCESSOR, INV_FPUCHIP, cpuid(), 0,
                     private.p_fputype_word);
}
void add_ioboard(void)
{
    if (ip64_rcp_revision) {
        add_to_inventory(INV_IOBD, INV_IP64_RCP, 0, 0, ip64_rcp_revision);
        add_to_inventory(INV_BUS, INV_IP64_PI, 0, 0, 0);
        add_to_inventory(INV_VIDEO, INV_IP64_VI, 0, 0, ip64_tv_type());
        add_to_inventory(INV_AUDIO, INV_IP64_AI, 0, 0, 0);
    }
    if (n64_caps) {
        add_to_inventory(INV_IOBD, INV_IP64_CART, n64_caps & CART_BOARD_MASK,
                         0, ip64_fw_size);
        if (n64_caps & (CAP_LED | CAP_RGB_LED | CAP_SI_EEPROM_RTC |
                        CAP_SRAM_256K | CAP_CIC_AUTO))
            add_to_inventory(INV_MISC, INV_IP64_CART_IO, 0, 0, n64_caps);
        if (ip64_rom_size)
            add_to_inventory(INV_DISK, INV_IP64_FLASH, 0, 0, ip64_rom_size);
    }
}
void init_all_devices(void)
{
    usbnattach(0);
    if (ip64_usb_host) ip64_usbh_attach();
}
void set_leds(int led) {}
void reset_leds(void) {}
void bump_leds(void) {}
void sys_setled(int led) {}
int set_nvram(char *key, char *value) { return ENODEV; }
void cache_preempt_limit(void) {}
int earlynofault(struct eframe_s *ep, uint code) { return 0; }
int dobuserr(struct eframe_s *ep, inst_t *pc, uint flag) { return 0; }
int dobuserre(struct eframe_s *ep, inst_t *pc, uint flag) { return 0; }
void idle_err(inst_t *pc, uint cause, void *k1, void *sp)
{
    panic("IP64 idle exception at %x, cause %x", pc, cause);
}
void softfp_adderr(void) { panic("IP64 softfp address fault"); }
void softfp_insterr(void) { panic("IP64 softfp instruction fault"); }
int sendintr(cpuid_t cpu, unchar code) { panic("IP64 IPI"); return ENODEV; }
extern void n64_rom_restart(unsigned);
static volatile int reset_pending;
static unsigned sector_writers;
#define REPORT(msg) n64_write(msg, sizeof(msg)-1)

static void
ip64_stop(int restart)
{
    int idle, warm;
    (void)spl7();
    /* Mask MI sources before touching VI or handing off to IPL3. */
    *(volatile unsigned *)0xa430000cu = 0x555;
    if (ip64_rcp_revision) ip64_ai_shutdown();
    /* IRIX mdboot runs here after the final filesystem sync. The IPL3
     * handoff uses the same ROM mapping and TV standard as cold boot. */
    if ((n64_usb_active || ip64_usb_host) && !panicstr) {
        n64cart_usb_shutdown();
        n64_usb_active = 0;
        ip64_usb_host = 0;
    }
    if (n64_caps & CAP_IRQ) n64_uart_control(0);
    idle = ip64_flash_idle();
    warm = restart && idle && !panicstr && !reset_pending;
    if (reset_pending || warm) *(volatile unsigned *)0xa4400000u = 0;
    if (reset_pending) {
        /* Never block on a full UART ring in the pre-NMI interval. */
        static const unsigned char msg[] =
            "\r\nIP64 RESET pre-NMI\r\nIP64 waiting for RESET\r\n";
        ip64_video_private = 1;
        n64_try_write(msg, sizeof(msg)-1);
    } else {
        ip64_video_private = 0;
        if (warm)
            REPORT("\r\nIP64 restarting through ROM IPL3\r\n");
        else if (!idle)
            REPORT("\r\nIP64 cartridge busy, restart cancelled\r\n");
        else
            REPORT("\r\nIP64 halted\r\n");
    }
    n64_pi_sync();
    if (warm) n64_rom_restart(ip64_tv_type());
    for (;;) {}
}

void prom_reinit(void) { ip64_stop(0); }
void prom_autoboot(void) { ip64_stop(1); }

/* Each PI transaction masks interrupts. Between transactions, a sector
 * that has been erased still needs its remaining pages programmed. Keep
 * UART and timer interrupts enabled while it finishes. There is no time
 * for a VFS-wide sync or a clean unmount during physical RESET. */
int ip64_sector_begin(void)
{
    unsigned sr = n64_pi_lock();
    int ok = !reset_pending;
    if (ok) ++sector_writers;
    n64_pi_unlock(sr);
    return ok;
}

void ip64_sector_end(void)
{
    unsigned sr = n64_pi_lock();
    if (!--sector_writers && reset_pending) ip64_stop(0);
    n64_pi_unlock(sr);
}

/* The first fast timeout installs fastick_maint under spl7. */
static void (*fast_handler)(struct eframe_s *);
volatile unsigned ip64_fast_ticks;
void setkgvector(void (*handler)()) { fast_handler = handler; }

extern void r4kcount_intr(struct eframe_s *);
extern void clock(struct eframe_s *), timein(void);
extern unsigned long cause_ip5_count, cause_ip6_count;
volatile unsigned ip64_compare_irqs, ip64_soft_irqs, ip64_cart_irqs;
volatile unsigned ip64_vm_probe, ip64_free_pages, ip64_main_ready;

/* VEC_int has saved the interrupted context and masked all CPU lines.
 * IRIX numbers Cause bits 1..8. The VR4300 manual calls them IP0..IP7.
 * Count supplies both the scheduling clock and the optional fast clock.
 */
int intr(struct eframe_s *ep, uint code, uint sr, uint cause)
{
    uint pending = sr & cause & SR_IMASK;
    int check_kp = 0;

    if (pending & CAUSE_IP5) {
        /* The PIF holds IP4 asserted until reset. IRIX numbers it IP5. */
        ep->ef_sr &= ~SR_IBIT5;
        n64_irq_mask &= ~SR_IBIT5;
        reset_pending = 1;
        if (!sector_writers) ip64_stop(0);
    }
    if (pending & CAUSE_IP8) {
        r4kcount_intr(ep);
        ++ip64_compare_irqs;
        while (cause_ip6_count) {
            --cause_ip6_count;
            if (fast_handler) {
                (*fast_handler)(ep);
                ++ip64_fast_ticks;
            } else {
                ackkgclock();
            }
        }
        while (cause_ip5_count) {
            --cause_ip5_count;
            clock(ep);
            check_kp = 1;
        }
    }
    if (pending & CAUSE_IP3) {
        /* The RCP line is shared. Ignore masked sources such as SI. */
        unsigned mi = *(volatile unsigned *)0xa4300008u &
                      *(volatile unsigned *)0xa430000cu;
        if (mi & 4) ip64_ai_intr();
        if (mi & 8) ip64_video_field();
    }
    if (pending & CAUSE_IP4) {
        if (!n64_cart_irq())
            panic("IP64 unclaimed cartridge interrupt");
        ++ip64_cart_irqs;
    }
    if (pending & CAUSE_SW1) {
        timein();
        ++ip64_soft_irqs;
    }
    if (pending & ~(CAUSE_IP8 | CAUSE_IP5 | CAUSE_IP4 | CAUSE_IP3 | CAUSE_SW1))
        panic("IP64 unexpected interrupt %x", pending);
    return check_kp;
}
void cpu_waitforreset(void) { prom_reinit(); }

/* Called by main on sthread0 after the early init table and spl0. */
void ip64_checkpoint(void)
{
    extern void n64_vm_report(unsigned, unsigned);
    extern pfn_t global_freemem_calculate(int);
    volatile unsigned *page;
    unsigned start, soft, ticks;
    unsigned before;

    /* The no-disk smoke test exercises K2 and both interrupt paths.
     * A real boot has no reason to allocate a test page or wait for ticks. */
    if (ip64_root_bytes || ip64_usb_root) {
        /* Arm PIF pre-NMI before the first writable root transaction. */
        n64_irq_mask |= SR_IBIT5;
        ip64_free_pages = global_freemem_calculate(0);
        ip64_main_ready = 1;
        return;
    }
    page = kvpalloc(1, VM_VM | VM_NOSLEEP, 0);
    if ((unsigned)page < (unsigned)K2BASE)
        panic("IP64 cannot allocate K2 probe page");
    page[0] = 0x49503634;
    page[NBPP / sizeof(*page) - 1] = ~page[0];
    if (page[0] != 0x49503634 || page[NBPP / sizeof(*page) - 1] != ~0x49503634U)
        panic("IP64 K2 readback failed");
    ip64_vm_probe = (unsigned)page;
    kvpfree((void *)page, 1);

    soft = ip64_soft_irqs;
    ticks = ip64_compare_irqs;
    before = lbolt;
    start = get_r4k_counter();
    setsoftclock();
    while (ip64_soft_irqs == soft || ip64_compare_irqs - ticks < 2)
        if ((unsigned)(get_r4k_counter() - start) > COUNT_HZ)
            panic("IP64 interrupt timeout");
    if ((unsigned)lbolt - before < 2)
        panic("IP64 clock failed to advance");
    ip64_free_pages = global_freemem_calculate(0);
    ip64_main_ready = 1;
    n64_vm_report(ip64_free_pages, lbolt);
}

/* Process zero must yield the CPU to the workers while boot pauses here. */
void ip64_wait_for_init(void)
{
    for (;;) delay(HZ);
}

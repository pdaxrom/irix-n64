/* Shared UP board hooks for the IP63 and IP64 IRIX kernels. */
short cputype = BOARD_CPU;
int maxcpus = 1;
pdaindr_t pdaindr[1];
struct kmem_ioaddr kmem_ioaddr[] = { { 0, 0 } };
extern unsigned BOARD_PAGES;
extern unsigned get_r4k_counter(void);
extern unsigned timer_freq, timer_unit, timer_high_unit, timer_maxsec;
int cpu_isvalid(int n) { return n == 0; }
int cpuboard(void) { return BOARD_CPU; }
int readadapters(uint type) { return 0; }

/* Boards without system ID PROMs report the fixed system ID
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
pfn_t node_getmaxclick(cnodeid_t node) { return BOARD_PAGES - 1; }
pfn_t setupbadmem(struct pfdat *p, pfn_t first, pfn_t last) { return 0; }
pfn_t szmem(pfn_t first, pfn_t cap)
{
    return cap && cap < BOARD_PAGES ? cap : BOARD_PAGES;
}
inst_t *get_except_norm(void)
{
    extern inst_t exception[];
    return exception;
}

/* IRIX uses half the CPU frequency for the Count register. */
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
        uint ticks = BOARD_TICKS(n);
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

/* cn passes kernel messages here without the STREAMS ONLCR conversion. */
void ducons_write(char *buf, int len)
{
    int i, start = 0;
    for (i = 0; i < len; ++i) {
        if (buf[i] != '\n' || (i && buf[i-1] == '\r')) continue;
        if (i > start) BOARD_WRITE(buf + start, i - start);
        BOARD_WRITE("\r\n", 2);
        start = i + 1;
    }
    if (len > start) BOARD_WRITE(buf + start, len - start);
}
void ducons_flush(void) { flushbus(); }
void du_init(void) {}
long arcs_write(long fd, void *buf, long count, long *done)
{
    *done = count > 0 ? BOARD_WRITE(buf, count) : 0;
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

/* systeminfo(_MIPS_SI_PROCESSORS) walks the CPU inventory, including
 * when the native compiler driver determines its default ISA. */
void add_cpuboard(void)
{
    add_to_inventory(INV_PROCESSOR, INV_CPUCHIP, cpuid(), 0,
                     private.p_cputype_word);
    add_to_inventory(INV_PROCESSOR, INV_FPUCHIP, cpuid(), 0,
                     private.p_fputype_word);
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
    panic(BOARD_NAME " idle exception at %x, cause %x", pc, cause);
}
void softfp_adderr(void) { panic(BOARD_NAME " softfp address fault"); }
void softfp_insterr(void) { panic(BOARD_NAME " softfp instruction fault"); }
int sendintr(cpuid_t cpu, unchar code) { panic(BOARD_NAME " IPI"); return ENODEV; }
/* The platform still owns interrupt routing and acknowledgement of
 * device interrupts. SGI timer_r4000 supplies both rates from Compare. */
static void (*fast_handler)(struct eframe_s *);
void setkgvector(void (*handler)()) { fast_handler = handler; }
extern void r4kcount_intr(struct eframe_s *);
extern void clock(struct eframe_s *), timein(void);
extern unsigned long cause_ip5_count, cause_ip6_count;

static int count_interrupt(struct eframe_s *ep, volatile unsigned *count,
                           volatile unsigned *fast)
{
    int check_kp = 0;
    r4kcount_intr(ep);
    ++*count;
    while (cause_ip6_count) {
        --cause_ip6_count;
        if (fast_handler) {
            (*fast_handler)(ep);
            ++*fast;
        } else ackkgclock();
    }
    while (cause_ip5_count) {
        --cause_ip5_count;
        clock(ep);
        check_kp = 1;
    }
    return check_kp;
}

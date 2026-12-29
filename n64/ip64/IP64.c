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

extern unsigned ip64_rcp_revision;
#include "video.h"
#include "kdsp.h"

#define BOARD_NAME "IP64"
#define BOARD_CPU CPU_IP64
#define BOARD_PAGES n64_ram_pages
#define BOARD_WRITE n64_write
#define COUNT_HZ 46875000U
#define BOARD_TICKS(n) (((n) * 375 + 7) / 8)
#include "../common/r4k-up.h"

void ip64_devices_register(void)
{
    extern void ip64_input_register(void);
    ip64_input_register();
    if (ip64_rcp_revision) kdsp_register(&ip64_ai);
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

volatile unsigned ip64_fast_ticks;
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
    if (pending & CAUSE_IP8)
        check_kp = count_interrupt(ep, &ip64_compare_irqs, &ip64_fast_ticks);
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

#include "../common/checkpoint.h"
/* Process zero must yield the CPU to the workers while boot pauses here. */
void ip64_wait_for_init(void)
{
    for (;;) delay(HZ);
}

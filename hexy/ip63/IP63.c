/* HexyCore single CPU R4K-compatible board support. */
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
#include "hx.h"
extern void hx_attach(void), hx_input_irq(int), hx_pcm_irq(void), hx_net_irq(void);
struct hx_stats hx_stats;
extern unsigned ip63_write(const char *, unsigned);
extern void ip63_uart_irq(void);
extern int ip63_sd_irq(void);
unsigned ip63_irq_mask = 0x0400;
#define BOARD_NAME "IP63"
#define BOARD_CPU CPU_IP63
#define BOARD_PAGES ip63_ram_pages
#define BOARD_WRITE ip63_write
#define COUNT_HZ 48000000U
#define BOARD_TICKS(n) ((n) * 48)
#include "../../n64/common/r4k-up.h"

void ip63_devices_register(void)
{
    extern void ip63_input_register(void);
    ip63_input_register();
}
void add_ioboard(void)
{
    add_to_inventory(INV_IOBD,HX_BOARD,96,0,IP63_RAM_BYTES >> 20);
    hx_attach();
}
void init_all_devices(void) {}

/* RST! resets the whole Dock including DDR and the DMA engines. HXE0
 * only resets the CPU, which is insufficient for an OS restart. */
#define UART ((volatile unsigned *)0xb0000000u)
#define WARM_RESET_CAP (1u << 19)
#define WARM_RESET_KEY 0x52535421u
#define REPORT(s) ip63_write(s, sizeof(s) - 1)
static void ip63_shutdown(int restart)
{
    extern int ip63_video_private;
    (void)spl7();
    ip63_video_private = 0;
    if (restart && !panicstr) {
        if (UART[2] & WARM_RESET_CAP) {
            REPORT("\r\nIP63 restarting through ROM\r\n");
            /* TX ready includes the last stop bit. */
            while (!(UART[0] & 1)) {}
            UART[7] = WARM_RESET_KEY;
            /* Only reached if a board advertises reset but ignores RST!. */
            us_delay(1000);
            REPORT("\r\nIP63 hardware reset failed\r\n");
        } else {
            REPORT("\r\nIP63 hardware reset unavailable\r\n");
        }
    }
    REPORT("\r\nIP63 halted. Press Reset to restart.\r\n");
    for (;;) {}
}
void prom_reinit(void) { ip63_shutdown(0); }
void prom_autoboot(void) { ip63_shutdown(1); }
volatile unsigned ip63_fast_ticks;
volatile unsigned ip63_compare_irqs, ip63_soft_irqs, ip63_uart_irqs;
volatile unsigned ip63_vm_probe, ip63_free_pages, ip63_main_ready;

/* VEC_int has saved the interrupted context and masked all CPU lines.
 * IRIX numbers Cause bits 1..8. The HexyCore manual calls them IP0..IP7.
 * Count supplies both the scheduling clock and the optional fast clock.
 */
int intr(struct eframe_s *ep, uint code, uint sr, uint cause)
{
    uint pending = sr & cause & SR_IMASK;
    int check_kp = 0;

    if (pending & CAUSE_IP8)
        check_kp = count_interrupt(ep, &ip63_compare_irqs, &ip63_fast_ticks);
    if ((pending & CAUSE_IP3) && !ip63_sd_irq()) {
        ip63_uart_irq();
        ++ip63_uart_irqs;
    }
    if (pending & CAUSE_IP4) { ++hx_stats.irq[3]; hx_pcm_irq(); }
    if (pending & CAUSE_IP5) { ++hx_stats.irq[4]; hx_input_irq(0); }
    if (pending & CAUSE_IP6) { ++hx_stats.irq[5]; hx_input_irq(1); }
    if (pending & CAUSE_IP7) { ++hx_stats.irq[6]; hx_net_irq(); }
    if (pending & CAUSE_SW1) {
        timein();
        ++ip63_soft_irqs;
    }
    if (pending & ~(CAUSE_IP8 | CAUSE_IP7 | CAUSE_IP6 | CAUSE_IP5 |
                    CAUSE_IP4 | CAUSE_IP3 | CAUSE_SW1))
        panic("IP63 unexpected interrupt %x", pending);
    return check_kp;
}
void cpu_waitforreset(void) { prom_reinit(); }

#include "../../n64/common/checkpoint.h"

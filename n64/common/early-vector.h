/* Shared low-memory ABI with tlb-entry.inc. */
#include "board-names.h"
struct fault_record {
    unsigned vector, cause, epc, badva, status;
    unsigned break_seen, pending_lo, cacheerr, error_epc;
};
#define FAULT (*(volatile struct fault_record *)0xa0000400u)

void
IP_BOOT(vm_report)(unsigned pages, unsigned ticks)
{
    uart_puts("IRIX main() K2 OK, lbolt=");
    uart_hex(ticks);
    uart_puts(" free pages=");
    uart_hex(pages);
    uart_puts("\r\n");
}

void
IP_BOOT(report_fault)(void)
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

/* Exercise the kernel's actual command loop with scripted PI replies. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cart.h"

static unsigned read_reg(unsigned);
static void write_reg(unsigned, unsigned);
#define CART_TEST
#define PI_STATUS 0u
#define READ read_reg
#define WRITE write_reg
#include "../ip64/flash.c"

unsigned n64_caps = CAP_ADDR32 | CAP_USB;
int n64_usb_active;
static unsigned sys = 0x411, irq, owned, masks, rearms, commands;
static unsigned pos, addr, cmd, ready, samples, sample_count;
static unsigned faults[4], lose_byte, failures, recovered, reports;
static unsigned stale, stale_reports, corrupt_command, mismatches, snapshots;
static unsigned since_rx, wel, busy;
static unsigned bad_status, status_pos, programs, erases, status_failures;
static unsigned late_wel, pending_wel, wel_recovered, wel_failures;
static const unsigned base = 0x0561f700;

void n64_uart_drain(void)
{
    assert(owned && !ready && !irq);
    since_rx = 0;
}

int n64pi_bus_enter(char *owner)
{
    assert(!owned && owner == &flash_owner);
    owned = 1;
    return 0;
}

void n64pi_bus_leave(char *owner)
{
    assert(owned && owner == &flash_owner && sys == 0x411);
    assert(irq == (n64_usb_active ? USB_IRQ_ENABLE : 0));
    since_rx = 0;
    owned = 0;
}

int ip64_sector_begin(void) { assert(0); return 0; }
void ip64_sector_end(void) { assert(0); }
void n64_pi_sync(void) {}
void ip64_ssi_report(unsigned a, unsigned pi, unsigned sr, unsigned ctrl)
{
    assert(!owned && a == base && !pi && sr == 1 && ctrl == 0x400);
    snapshots++;
}
void ip64_io_report(const char *reason, unsigned a, unsigned count, unsigned state)
{
    assert(!owned);
    if (!strcmp(reason, "WEL cleared after resample")) {
        assert(a == base && count == 1 && state == 0x42);
        wel_recovered++;
        return;
    }
    if (!strcmp(reason, "program failed")) {
        assert(a == base && count && state == 0x42);
        wel_failures++;
        return;
    }
    if (!strcmp(reason, "erase failed")) {
        assert(a == (base & ~4095u) && count && state == 0x10140000);
        status_failures++;
        return;
    }
    assert(a == base);
    if (!strcmp(reason, "SYS_CTRL invalid")) {
        assert(!count && state == faults[3]);
        failures++;
    } else if (!strcmp(reason, "recovered")) {
        assert(count == 256 && !state);
        recovered++;
    } else if (!strcmp(reason, "SSI data invalid")) {
        assert(count == 6 + 73 && state == 0x10140000);
    } else if (!strcmp(reason, "SSI stale RX")) {
        assert(count == 6 + 31 && state == 3);
        stale_reports++;
    } else if (!strcmp(reason, "SSI verify mismatch")) {
        assert(count == 6 + 16 && state == 0x1011);
        mismatches++;
    } else {
        assert(!strcmp(reason, "SYS_CTRL resampled") && count == 0x411 && state == 0x11);
        reports++;
    }
}

static unsigned read_reg(unsigned reg)
{
    static const unsigned char id[] = {0, 0xc2, 0x20, 0x1b};
    if (reg == FW_SIZE) return 42444;
    assert(owned && !irq);
    if (reg == SYS_CTRL) return samples < sample_count ? faults[samples++] : sys;
    assert(!(sys & IDLE));
    if (reg == SSI_SR) {
        if (!ready && stale && pos == 6 + 31) {
            stale--;
            return 3;
        }
        return ready ? 3 : 1;
    }
    assert(reg == SSI_DR && ready);
    ready = 0;
    /* At one UART byte per seven SSI bytes, an uninterrupted page
     * transfer would overrun the PL011 before PI is released. */
    ++since_rx;
    assert(since_rx < 33 * 7);
    if (cmd == 5 && busy && bad_status && pos == status_pos) {
        bad_status--;
        return 0x10140000;
    }
    if (cmd == 5 && pos == 2) {
        if (busy) { --busy; return 0x43; }
        if (pending_wel) { --pending_wel; return 0x42; }
        return 0x40 | wel;
    }
    if (cmd == 0x12 || cmd == 0x21) return 0;
    if (cmd == 0x9f) return id[pos - 1];
    if (pos <= 6) return 0;
    if (lose_byte && pos == 6 + 74) {
        lose_byte--;
        return 0x10140000;
    }
    if (commands == corrupt_command && pos == 6 + 17) return 0x11;
    return (addr + pos - 7) & 255;
}

static void write_reg(unsigned reg, unsigned value)
{
    assert(owned);
    if (reg == USB_CTRL) {
        assert(n64_usb_active && sys == 0x411 && value == (irq ^ USB_IRQ_ENABLE));
        irq = value;
        if (irq) rearms++;
        else masks++;
        return;
    }
    assert(!irq);
    if (reg == SYS_CTRL) {
        assert((value & ~IDLE) == 0x400);
        sys = value;
        if (sys & CS_HIGH) pos = ready = 0;
        return;
    }
    assert(reg == SSI_DR && !(sys & IDLE) && !ready && value <= 255);
    ready = 1;
    if (!pos) {
        cmd = value;
        if (cmd == 4) wel = pending_wel = 0;
        else if (cmd == 6) wel = 2;
        else if (cmd == 0x12 || cmd == 0x21) {
            assert(wel && !busy);
            if (cmd == 0x21) erases++;
            else programs++;
            wel = 0;
            pending_wel = late_wel;
            busy = cmd == 0x21 ? 200 : 2;
        } else assert(cmd == 0x0c || cmd == 0x9f || cmd == 5);
        addr = 0;
        commands++;
    } else if (pos <= 4) addr = addr << 8 | value;
    pos++;
}

int main(void)
{
    unsigned fw, before;
    unsigned char buf[512];
    assert(ip64_flash_info(&fw) == 128u << 20 && fw == 42444);
    assert(ip64_flash_writable());
    assert(!ip64_flash_replace(0,buf) && !ip64_flash_replace(61440,buf));
    assert(!ip64_flash_replace(65537,buf) && !ip64_flash_replace(128u<<20,buf));
    assert(!ip64_flash_replace(65536,NULL));
    assert(idle_ctrl == 0x411 && !masks && !rearms);
    n64_usb_active = 1;
    irq = USB_IRQ_ENABLE;
    faults[0] = 4;
    faults[1] = 0x100c0000;
    faults[2] = 0x11; /* Valid mode bits but wrong SRAM size. */
    sample_count = 3;
    assert(ip64_flash_read(base, buf, sizeof(buf)));
    assert(reports == 1 && samples == 3 && masks == 2 && rearms == 2 && commands == 3);
    for (unsigned i = 0; i < sizeof(buf); i++) assert(buf[i] == (i & 255));

    before = commands;
    for (unsigned i = 0; i < 4; i++) faults[i] = 0x100c0000;
    samples = 0;
    sample_count = 4;
    assert(!ip64_flash_read(base, buf, sizeof(buf)));
    assert(samples == 4 && failures == 1 && commands == before && masks == rearms);

    lose_byte = 1;
    memset(buf, 0, sizeof(buf));
    assert(ip64_flash_read(base, buf, sizeof(buf)));
    assert(recovered == 1 && commands == before + 4 && masks == rearms);
    for (unsigned i = 0; i < sizeof(buf); i++) assert(buf[i] == (i & 255));

    before = commands;
    stale = 1;
    assert(ip64_flash_read(base, buf, 256));
    assert(stale_reports == 1 && recovered == 2 && commands == before + 3);
    before = commands;
    lose_byte = 2;
    corrupt_command = before + 4;
    memset(buf,0xff,sizeof(buf));
    assert(!ip64_flash_read(base, buf, sizeof(buf)));
    assert(mismatches == 1 && recovered == 2 && commands == corrupt_command);
    assert(buf[16] == 0x10 && buf[256] == 0xff && masks == rearms);
    before = commands;
    lose_byte = 3;
    assert(!ip64_flash_read(base, buf, 256));
    assert(!lose_byte && recovered == 2 && commands == before + 3);
    assert(snapshots == 8 && !programs && !erases && masks == rearms);
    puts("PASS stale RX, bounded retries and independent SSI read comparison");
    faults[0] = 0;
    samples = 0;
    sample_count = 1;
    assert(ip64_flash_read(base, buf, 1));
    assert(reports == 1 && samples == 1 && masks == rearms);
    for (status_pos = 0; status_pos <= 2; ++status_pos) {
        bad_status = status_pos != 0;
        assert(change(base, buf) && !busy && !wel && !bad_status);
        assert(programs == status_pos + 1);
        bad_status = status_pos != 0;
        assert(change(base & ~4095u, NULL) && !busy && !wel && !bad_status);
        assert(erases == status_pos + 1);
    }
    late_wel = 1;
    assert(change(base, buf) && wel_recovered == 1 && !pending_wel && programs == 4);
    late_wel = 2;
    assert(change(base & ~4095u, NULL) && !pending_wel && erases == 4);
    late_wel = 5;
    assert(!change(base, buf) && wel_failures == 1 && !pending_wel && programs == 5);
    late_wel = 0;
    puts("PASS transient and persistent WEL after WIP clears without command replay");
    status_pos = bad_status = 2;
    assert(!change(base & ~4095u, NULL));
    assert(erases == 5 && !bad_status && status_failures == 1);
    assert(masks == rearms);
    puts("PASS transient and persistent SSI status faults without replaying flash commands");
    puts("PASS flash control, save settings, USB IRQ, read restart and UART during read/program/erase");
}

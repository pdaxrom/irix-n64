/* N64cart SPI. Keep the save settings intact across all commands. */
#include "cart.h"
#ifndef CART_TEST
#define PI_STATUS (*(volatile unsigned *)0xa4600010u)
#define CART(r) (*(volatile unsigned *)(0xbfd01000u + (r)))
#define READ(r) CART(r)
#define WRITE(r, v) (CART(r) = (v))
#endif
#define SYS_CTRL 12
#define SSI_SR 16
#define SSI_DR 20
#define FW_SIZE 24
#define CS_HIGH 1u
#define QUAD 16u
#define IDLE (CS_HIGH | QUAD)
#define USB_IRQ_ENABLE 0x10u
/* A 256-byte SPI transfer can outlast the PL011's 32-byte FIFO
 * (2.78 ms at 115200 8N1). Sample RX between completed SSI exchanges
 * without releasing PI, changing chip select or dispatching interrupts. */
#define RX_INTERVAL 64u
static char flash_owner;
static unsigned capacity, idle_ctrl;
static int reported_resample;
static unsigned writable_from;

static int
pi_ready(void)
{
    unsigned tries = 100000;
    while (PI_STATUS & 3)
        if (!--tries) return 0;
    return 1;
}

/* SYS_CTRL returns zero in its upper halfword. Learn the manager's save
 * settings before USB starts. Only this driver writes SYS_CTRL afterwards.
 * Never copy an unverified bus value back into the cartridge.
 * Return the number of samples, zero for a mismatch, or -1 for busy PI. */
static int
read_idle(unsigned *sample, unsigned *rejected)
{
    unsigned previous = 0, tries;
    for (tries = 0; tries < 4; ++tries) {
        if (!pi_ready()) return -1;
        *sample = READ(SYS_CTRL);
        if (idle_ctrl) {
            if (*sample == idle_ctrl) return tries + 1;
            *rejected = *sample;
        } else if (*sample <= 0xffff && (*sample & IDLE) == IDLE) {
            if (*sample == previous) {
                idle_ctrl = previous;
                return tries + 1;
            }
            if (previous) *rejected = previous;
            previous = *sample;
        } else {
            *rejected = *sample;
            previous = 0;
        }
    }
    return 0;
}

/* CP0.Status masks the VR4300 only. USB_CTRL gates the USB interrupt
 * on the RP2040 core that services PI. Neither write asserts USB_RESET.
 * Controller events stay pending until the firmware IRQ is rearmed. */
static int
usb_irq(unsigned enable)
{
    if (!pi_ready()) return 0;
    WRITE(USB_CTRL, enable);
    n64_pi_sync();
    return pi_ready();
}

/* A partial read is retryable only after the firmware has taken the chip out
 * of command mode. A busy PI or an unexpected owner is a hard error. */
enum result { FAILED, COMPLETE, RETRY };
enum read_op { JEDEC, FETCH, VERIFY };

static enum result
transfer(unsigned addr, unsigned char *out, unsigned len, enum read_op op)
{
    unsigned ctrl = 0, i = 0, skip, value, tries, status = 0;
    unsigned fault_pi = 0, fault_sr = 0, fault_ctrl = 0;
    int snapshot = 0;
    unsigned rejected = 0;
    int samples = 0, expected = idle_ctrl ? 1 : 2;
    int usb = n64_usb_active;
    const char *reason = 0;
    enum result result = FAILED;
    int wide = (n64_caps & CAP_ADDR32) != 0;
    int identify = op == JEDEC;
    if (n64pi_bus_enter(&flash_owner)) {
        ip64_io_report("PI owned", addr, len, 0);
        return FAILED;
    }
    if (usb && !usb_irq(0)) goto leave;
    samples = read_idle(&ctrl, &rejected);
    if (samples < 0) goto leave;
    if (!samples) {
        reason = "SYS_CTRL invalid";
        status = ctrl;
        goto leave;
    }
    if (!pi_ready()) goto leave;
    WRITE(SYS_CTRL, (ctrl | CS_HIGH) & ~QUAD);
    if (!pi_ready()) goto restore;
    WRITE(SYS_CTRL, ctrl & ~(CS_HIGH | QUAD));
    skip = identify ? 1 : (wide ? 6 : 5);
    for (i = 0; i < skip + len; i++) {
        if (i == 0)
            value = identify ? 0x9f : (wide ? 0x0c : 0x0b);
        else if (i + 1 < skip)
            value = addr >> (8 * (skip - 2 - i));
        else
            value = 0;
        tries = 10000;
        do {
            if (!pi_ready()) goto restore;
            status = READ(SSI_SR);
            /* We issue only one byte at a time. An unread response
             * before TX would shift all subsequent data by one byte. */
            if (status == 1) break;
            if (status == 2 || status == 3) {
                reason = "SSI stale RX";
                result = RETRY;
                goto restore;
            }
            if (!--tries) {
                reason = "SSI TX timeout";
                result = RETRY;
                goto restore;
            }
        } while (1);
        if (!pi_ready()) goto restore;
        WRITE(SSI_DR, value & 255);
        tries = 10000;
        do {
            if (!pi_ready()) goto restore;
            status = READ(SSI_SR);
            if ((status & 2) && status <= 3) break;
            if (!--tries) {
                reason = "SSI RX timeout";
                result = RETRY;
                goto restore;
            }
        } while (1);
        if (!pi_ready()) goto restore;
        value = READ(SSI_DR);
        if (value > 255) {
            status = value;
            reason = "SSI data invalid";
            result = RETRY;
            goto restore;
        }
        if (i >= skip) {
            if (op != VERIFY) *out = value;
            else if (*out != value) {
                reason = "SSI verify mismatch";
                status = (*out << 8) | value;
                goto restore;
            }
            ++out;
        }
        if ((i + 1) % RX_INTERVAL == 0) n64_uart_drain();
    }
    result = COMPLETE;
restore:
    /* Observe the FIFO before leaving SPI mode clears it. Reading DR
     * again here would consume a byte. Log only after releasing PI. */
    if (result == RETRY || (op == VERIFY && reason)) {
        fault_pi = PI_STATUS;
        if (!pi_ready()) goto busy;
        fault_sr = READ(SSI_SR);
        if (!pi_ready()) goto busy;
        fault_ctrl = READ(SYS_CTRL);
        snapshot = 1;
    }
    if (!pi_ready()) goto busy;
    WRITE(SYS_CTRL, (ctrl | CS_HIGH) & ~QUAD);
    if (!pi_ready()) goto busy;
    WRITE(SYS_CTRL, ctrl | CS_HIGH);
    if (!pi_ready()) goto busy;
    if (result == RETRY) {
        int restored = read_idle(&ctrl, &rejected);
        if (restored < 0) goto busy;
        if (!restored) {
            reason = "restore";
            status = ctrl;
            result = FAILED;
        }
    }
    goto leave;
busy:
    result = FAILED;
    reason = "PI restore busy";
    status = PI_STATUS;
leave:
    if (usb && !usb_irq(USB_IRQ_ENABLE)) {
        reason = "PI USB rearm";
        status = PI_STATUS;
        result = FAILED;
    }
    if (result == FAILED && !reason) {
        reason = "PI busy";
        status = PI_STATUS;
    }
    n64pi_bus_leave(&flash_owner);
    if (result != COMPLETE) {
        ip64_io_report(reason, addr, i, status);
        if (snapshot) ip64_ssi_report(addr, fault_pi, fault_sr, fault_ctrl);
    } else if (samples > expected && !reported_resample) {
        reported_resample = 1;
        ip64_io_report("SYS_CTRL resampled", addr, ctrl, rejected);
    }
    return result;
}

unsigned
ip64_flash_info(unsigned *fw)
{
    unsigned char id[3];
    writable_from = 0;
    if (!n64_caps || !pi_ready()) return 0;
    *fw = READ(FW_SIZE);
    if (!*fw || transfer(0, id, sizeof(id), JEDEC) != COMPLETE) return 0;
    if (id[0] == 0xef && id[1] == 0x40 && id[2] == 0x20)
        capacity = 64u << 20;
    else if (id[0] && id[0] != 255 && id[2] >= 21 && id[2] <= 27)
        capacity = 1u << id[2];
    else return 0;
    if (capacity > (16u << 20) && !(n64_caps & CAP_ADDR32)) return 0;
    /* Only enable writes for devices handled by N64cart ROM Manager.
     * Confirm the firmware boundary independently before allowing erase. */
    if (((id[0] == 0xc2 && id[1] == 0x20 && id[2] == 0x1b) ||
        (id[0] == 0xef && id[1] == 0x40 && (id[2] == 0x20 ||
         (id[2] >= 0x15 && id[2] <= 0x19)))) &&
        *fw < capacity && pi_ready() && READ(FW_SIZE) == *fw)
        writable_from = (*fw + 32767u) & ~32767u;
    return capacity;
}

int
ip64_flash_read(unsigned addr, unsigned char *dst, unsigned len)
{
    if (addr > capacity || len > capacity - addr) return 0;
    while (len) {
        unsigned n = len > 256 ? 256 : len;
        enum result result = transfer(addr, dst, n, FETCH);
        /* Two consecutive partial reads can fail at different offsets.
         * Start each retry at the original address after restoring quad
         * mode and releasing PI. Require independent byte-for-byte
         * confirmation before publishing a recovered chunk. */
        if (result == RETRY) {
            unsigned retries;
            for (retries = 0; result == RETRY && retries < 2; ++retries)
                result = transfer(addr, dst, n, FETCH);
            if (result == COMPLETE) result = transfer(addr, dst, n, VERIFY);
            if (result == COMPLETE) ip64_io_report("recovered", addr, n, 0);
        }
        if (result != COMPLETE) return 0;
        dst += n;
        addr += n;
        len -= n;
    }
    return 1;
}

/* SPI operations are synchronous and always restore the original SYS_CTRL.
 * Don't fetch IPL3 through the cart if PI or the ROM mapping is unavailable. */
int ip64_flash_idle(void)
{
    unsigned ctrl, rejected = 0;
    return pi_ready() && (!idle_ctrl || read_idle(&ctrl,&rejected) > 0);
}

int ip64_flash_writable(void) { return writable_from != 0; }

/* One CS pulse, with the PI already owned and quad mode disabled. */
static int
command(unsigned ctrl, unsigned op, unsigned addr,
        const unsigned char *page, unsigned *sr)
{
    unsigned i, n, v, tries, status, invalid = 0;
    unsigned width = n64_caps & CAP_ADDR32 ? 4 : 3;
    if (!pi_ready()) return 0;
    WRITE(SYS_CTRL, ctrl & ~CS_HIGH);
    n = op == 5 ? 2 : (op == 6 || op == 4) ? 1 : 1 + width + (page ? 256 : 0);
    for (i = 0; i < n; i++) {
        if (!i) v = op;
        else if (op == 5) v = 0;
        else if (i <= width) v = (addr >> (8 * (width - i))) & 255;
        else v = page[i - width - 1];
        for (tries = 10000; tries; --tries) {
            if (!pi_ready()) return 0;
            status = READ(SSI_SR);
            if (status == 1) break;
        }
        if (!tries || !pi_ready()) return 0;
        WRITE(SSI_DR, v);
        for (tries = 10000; tries; --tries) {
            if (!pi_ready()) return 0;
            status = READ(SSI_SR);
            if (status == 2 || status == 3) break;
        }
        if (!tries || !pi_ready()) return 0;
        v = READ(SSI_DR);
        if (v > 255) {
            if (!sr) return 0;
            invalid = v;
        }
        if ((i + 1) % RX_INTERVAL == 0) n64_uart_drain();
    }
    if (sr) *sr = invalid ? invalid : v;
    if (!pi_ready()) return 0;
    WRITE(SYS_CTRL, ctrl);
    return pi_ready();
}

/* The SSI data port can return a value outside the byte range. Finish
 * the entire RDSR exchange and release CS before sampling again. Never
 * retry an incomplete SPI exchange or replay a flash mutation. */
static int
flash_status(unsigned ctrl, unsigned *sr)
{
    unsigned attempt;
    for (attempt = 0; attempt < 2; ++attempt) {
        if (!command(ctrl, 5, 0, 0, sr)) return 0;
        if (*sr <= 255) return 1;
    }
    return 0;
}

/* Keep readers out while the chip is busy. Release PI between pages.
 * Never replay a partially sent program or erase. */
static int
change(unsigned addr, const unsigned char *page)
{
    unsigned ctrl, rejected = 0, op, sr = 0, tries = 0;
    unsigned pending = 0, confirmations = 0;
    static int reported_wel;
    int usb = n64_usb_active, ok = 0;
    if (n64pi_bus_enter(&flash_owner)) return 0;
    if (usb && !usb_irq(0)) goto leave;
    if (read_idle(&ctrl, &rejected) <= 0 || !pi_ready()) goto leave;
    ctrl &= ~QUAD;
    WRITE(SYS_CTRL, ctrl);
    op = page ? 0x02 : 0x20;
    if (n64_caps & CAP_ADDR32) op |= page ? 0x10 : 0x01;
    if (!flash_status(ctrl, &sr) || (sr & 1) ||
        !command(ctrl, 6, 0, 0, 0) || !flash_status(ctrl, &sr) ||
        (sr & 3) != 2 || !command(ctrl, op, addr, page, 0)) goto restore;
    for (tries = 100000; tries; --tries) {
        /* Erase can keep the flash busy for many status commands. */
        if (tries % 16 == 0) {
            if (!pi_ready()) break;
            n64_uart_drain();
        }
        if (!flash_status(ctrl, &sr)) break;
        if (sr & 1) continue;
        if (!(sr & 2)) {
            ok = 1;
            break;
        }
        /* MX66L1G45G can report WIP clear with WEL still set at the
         * end of a page program. Confirm WEL with a fresh RDSR, never
         * reissue the mutation. A rejected command can leave WEL set
         * indefinitely. Limit these extra idle samples independently. */
        if (!confirmations) pending = sr;
        if (++confirmations > 3) break;
    }
restore:
    if (!pi_ready()) { ok = 0; goto leave; }
    WRITE(SYS_CTRL, ctrl);
    if (!ok) command(ctrl, 4, 0, 0, 0);
    if (!pi_ready()) { ok = 0; goto leave; }
    WRITE(SYS_CTRL, idle_ctrl);
    if (!pi_ready() || read_idle(&ctrl, &rejected) <= 0) ok = 0;
leave:
    if (usb && !usb_irq(USB_IRQ_ENABLE)) ok = 0;
    n64pi_bus_leave(&flash_owner);
    if (!ok) ip64_io_report(page ? "program failed" : "erase failed",
                            addr, tries, sr);
    else if (confirmations && !reported_wel) {
        reported_wel = 1;
        ip64_io_report("WEL cleared after resample", addr, confirmations, pending);
    }
    return ok;
}

/* Unchanged pages need no programming. A transition from 0 to 1 requires
 * an erase followed by restoring every non-blank page of the sector. */
int
ip64_flash_replace(unsigned addr, const unsigned char *src)
{
    unsigned char old[256];
    unsigned i, j, dirty = 0, nonempty = 0, erase = 0;
    if (!writable_from || !src || (addr & 4095) || addr < writable_from ||
        addr > capacity - 4096) return 0;
    for (i = 0; i < 4096; i += 256) {
        if (!ip64_flash_read(addr+i, old, 256)) goto fail;
        for (j = 0; j < 256; j++) {
            unsigned v = src[i+j];
            if (v != old[j]) dirty |= 1u << (i/256);
            if (v != 255) nonempty |= 1u << (i/256);
            if (v & ~old[j]) erase = 1;
        }
    }
    if (!dirty) return 1;
    if (!ip64_sector_begin()) return 0;
    if (erase) {
        if (!change(addr, 0)) goto failed_change;
        dirty = nonempty;
    }
    for (i = 0; i < 4096; i += 256)
        if ((dirty & (1u << (i/256))) && !change(addr+i, src+i)) goto failed_change;
    ip64_sector_end();
    for (i = 0; i < 4096; i += 256) {
        if (!ip64_flash_read(addr+i, old, 256)) goto fail;
        for (j = 0; j < 256; j++)
            if (old[j] != src[i+j]) goto fail;
    }
    return 1;
failed_change:
    ip64_sector_end();
fail:
    writable_from = 0;
    ip64_io_report("flash write disabled", addr, i, dirty);
    return 0;
}

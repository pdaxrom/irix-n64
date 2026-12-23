/* N64cart SPI read path. Never enable programs, erase or change flash mode
 * permanently. Limit each PI critical section to 256 bytes for USB and RX. */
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
static char flash_owner;
static unsigned capacity, idle_ctrl;
static int reported_resample;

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

static enum result
transfer(unsigned addr, unsigned char *out, unsigned len, int identify)
{
    unsigned ctrl = 0, i = 0, skip, value, tries, status = 0;
    unsigned rejected = 0;
    int samples = 0, expected = idle_ctrl ? 1 : 2;
    int usb = n64_usb_active;
    const char *reason = 0;
    enum result result = FAILED;
    int wide = (n64_caps & CAP_ADDR32) != 0;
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
            if ((status & 1) && status <= 3) break;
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
        if (i >= skip) *out++ = value;
    }
    result = COMPLETE;
restore:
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
    if (result != COMPLETE)
        ip64_io_report(reason, addr, i, status);
    else if (samples > expected && !reported_resample) {
        reported_resample = 1;
        ip64_io_report("SYS_CTRL resampled", addr, ctrl, rejected);
    }
    return result;
}

unsigned
ip64_flash_info(unsigned *fw)
{
    unsigned char id[3];
    if (!n64_caps || !pi_ready()) return 0;
    *fw = READ(FW_SIZE);
    if (!*fw || transfer(0, id, sizeof(id), 1) != COMPLETE) return 0;
    if (id[0] == 0xef && id[1] == 0x40 && id[2] == 0x20)
        capacity = 64u << 20;
    else if (id[0] && id[0] != 255 && id[2] >= 21 && id[2] <= 27)
        capacity = 1u << id[2];
    else return 0;
    if (capacity > (16u << 20) && !(n64_caps & CAP_ADDR32)) return 0;
    return capacity;
}

int
ip64_flash_read(unsigned addr, unsigned char *dst, unsigned len)
{
    if (addr > capacity || len > capacity - addr) return 0;
    while (len) {
        unsigned n = len > 256 ? 256 : len;
        enum result result = transfer(addr, dst, n, 0);
        /* Restart the entire read-only command, including any bytes
         * already copied. Never advance the destination on failure. */
        if (result == RETRY) {
            result = transfer(addr, dst, n, 0);
            if (result == COMPLETE) ip64_io_report("recovered", addr, n, 0);
        }
        if (result != COMPLETE) return 0;
        dst += n;
        addr += n;
        len -= n;
    }
    return 1;
}

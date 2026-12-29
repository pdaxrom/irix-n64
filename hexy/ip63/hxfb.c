/* The scanout owns a separate text plane. The two client surfaces can
 * carry either pixel format. The CPU sees the device's LE RGB565 bytes. */
#include "hxkern.h"
#include <font.h>
#define V HX_REG(0x10041000)
#define PAL HX_REG(0x10040000)
#define BL HX_REG(0x10041400)
#define CUR HX_REG(0x10041800)
#define PIX (640 * 480)
static unsigned char *screen, *page[2], *draw;
static unsigned depth = 8, accel, graphics, failed, transfer;
static unsigned char text[30][80];
static unsigned row, col, esc, p1, p2, second;
static int online;
static int waitbits(volatile unsigned *r, unsigned mask, unsigned expected)
{
    unsigned then = HX_CLK;
    while ((*r & mask) != expected)
        if (HX_CLK - then > 4800000u)
            return ETIMEDOUT;
    return 0;
}
static int show(unsigned char *p, unsigned bits)
{
    unsigned idx = bits == 8 ? 10 : 11;
    unsigned frame, t;
    __synchronize();
    V[idx] = HX_PA(p);
    /* Frame bases latch even with scanout off. On the initial enable,
     * turning on DMA first can fetch from the reset address until vblank. */
    if (waitbits(V + idx + 2, ~0u, HX_PA(p)))
        return ETIMEDOUT;
    if (V[9] != (bits == 16)) {
        V[9] = bits == 16;
        frame = V[6];
        t = HX_CLK;
        while (V[6] == frame)
            if (HX_CLK - t > 4800000u)
                return ETIMEDOUT;
    }
    V[1] = 1;
    return 0;
}
static int rect(unsigned char *p, unsigned bits, struct hx_rect *r)
{
    unsigned pix = bits / 8, n = r->w * pix, step = pix * 640, flags = bits == 16 ? 4 : 0;
    unsigned src = 0, dst, color;
    if (!accel)
        return ENOTTY;
    if (!r->w || !r->h || r->w > 640 || r->h > 480 || r->x > 640 - r->w || r->y > 480 - r->h ||
        r->copy > 1 || (!r->copy && r->pixel >= (1u << bits)))
        return EINVAL;
    if (failed || (BL[0] & 2))
        return EIO;
    if (BL[0] & 1)
        return EBUSY;
    dst = r->y * step + r->x * pix;
    if (r->copy) {
        if (r->sx > 640 - r->w || r->sy > 480 - r->h)
            return EINVAL;
        src = r->sy * step + r->sx * pix;
        if (src == dst)
            return 0;
        flags |= 1;
        if (src < dst) {
            unsigned end = (r->h - 1) * step + n - 1;
            src += end;
            dst += end;
            flags |= 2;
        }
    }
    color = bits == 8 ? r->pixel * 257 : r->pixel;
    __synchronize();
    BL[0] = HX_PA(p) + src;
    BL[1] = HX_PA(p) + dst;
    BL[2] = (r->h << 16) | n;
    BL[3] = (color << 16) | flags;
    if (waitbits(BL, 1, 0) || (BL[0] & 2)) {
        failed = 1;
        return EIO;
    }
    flush_cache();
    return 0;
}
static void cell(unsigned y, unsigned x, unsigned c)
{
    unsigned j, b, a;
    unsigned *dst;
    if (!online || graphics)
        return;
    dst = (unsigned *)(screen + (y * 16 * 640 + x * 8));
    for (j = 0; j < 16; j++, dst += 160) {
        b = font[c >= 32 && c <= 126 ? c - 32 : 0][j];
        if (j == 15 && y == row && x == col)
            b ^= 255;
        a = ((b & 128) << 17) | ((b & 64) << 10) | ((b & 32) << 3) | ((b & 16) >> 4);
        dst[0] = a;
        dst[1] = ((b & 8) << 21) | ((b & 4) << 14) | ((b & 2) << 7) | (b & 1);
    }
}
static void clear_rows(unsigned first)
{
    bzero(text[first], (30 - first) * 80);
    if (online && !graphics)
        bzero(screen + first * 10240, (30 - first) * 10240);
}
static void newline(void)
{
    struct hx_rect r;
    if (++row < 30)
        return;
    cell(29, col, text[29][col]);
    row = 29;
    bcopy(text[1], text[0], 29 * 80);
    if (online && !graphics) {
        bzero(&r, sizeof(r));
        r.sy = 16;
        r.copy = 1;
        r.w = 640;
        r.h = 464;
        if (rect(screen, 8, &r) && !failed)
            bcopy(screen + 10240, screen, 29 * 10240);
    }
    clear_rows(29);
}
static void emit(unsigned c)
{
    unsigned x = col, y = row;
    if (esc) {
        if (esc == 1) {
            esc = c == '[' ? 2 : 0;
            p1 = p2 = second = 0;
            return;
        }
        if (c >= '0' && c <= '9') {
            unsigned *v = second ? &p2 : &p1;
            if (*v < 100)
                *v = *v * 10 + c - '0';
            return;
        }
        if (c == ';') {
            second = 1;
            return;
        }
        if (c == 'H' || c == 'f') {
            row = p1 && p1 <= 30 ? p1 - 1 : 0;
            col = p2 && p2 <= 80 ? p2 - 1 : 0;
        }
        if (c == 'J' && p1 == 2) {
            row = col = 0;
            clear_rows(0);
        }
        if (c == 'K') {
            unsigned i;
            for (i = col; i < 80; i++) {
                text[row][i] = 0;
                cell(row, i, 0);
            }
        }
        esc = 0;
    } else if (c == 27) {
        esc = 1;
        return;
    } else if (c == '\r')
        col = 0;
    else if (c == '\n') {
        col = 0;
        newline();
    } else if (c == 8) {
        if (col)
            col--;
    } else if (c == 9) {
        col = (col + 8) & ~7;
        if (col >= 80) {
            col = 0;
            newline();
        }
    } else if (c >= 32 && c < 127) {
        text[row][col] = c;
        if (++col == 80) {
            col = 0;
            cell(y, x, c);
            newline();
            y = row;
            x = 0;
        }
    }
    cell(y, x, text[y][x]);
    cell(row, col, text[row][col]);
}
void hx_console_clear(void)
{
    row = col = esc = p1 = p2 = second = 0;
    clear_rows(0);
    cell(0, 0, 0);
}
void hx_console(const char *p, unsigned n)
{
    while (n--)
        emit((unsigned char)*p++);
}
void hx_text(void)
{
    unsigned y, x;
    if (!online || failed)
        return;
    if (accel && !waitbits(CUR, 1, 0))
        CUR[0] = 0;
    graphics = 0;
    PAL[0] = 0;
    PAL[1] = 0x3ffff;
    for (y = 0; y < 30; y++)
        for (x = 0; x < 80; x++)
            cell(y, x, text[y][x]);
    if (show(screen, 8))
        online = 0;
    depth = 8;
    draw = page[0];
}
void hx_video(void)
{
    unsigned i;
    volatile unsigned *status = V + 5;
#ifdef HX_FAULT_TEST
    static volatile unsigned busy;
    status = &busy;
#endif
    if (V[0] != 0x4d564701 || !(V[5] & 16))
        return;
    V[1] = 0;
    if (waitbits(status, 32, 32)) {
        printf("HX video idle timeout\n");
        return;
    }
    accel = V[5] & 64;
    screen = hx_dma(PIX, 4096);
    if (!screen)
        return;
    online = 1;
    hx_text();
    if (!online)
        return;
    for (i = 0; i < 2; i++) {
        page[i] = hx_dma(PIX * 2, 4096);
        if (!page[i])
            return;
        bzero(page[i], PIX * 2);
    }
    draw = page[0];
    V[5] = 1;
    hx_node(FB, "fb0", INV_GRAPHICS, HX_FB, V[5] & 80);
}
int hx_fb_io(uio_t *u, int writing)
{
    unsigned size = PIX * (depth / 8), off = u->uio_offset, n;
    int rc;
    if (failed)
        return EIO;
    if (u->uio_offset < 0 || u->uio_offset > size)
        return EINVAL;
    n = MIN(size - off, u->uio_resid);
    if (writing && u->uio_resid > size - off)
        return ENOSPC;
    if (transfer)
        return EBUSY;
    transfer = 1;
    rc = uiomove(draw + off, n, writing ? UIO_WRITE : UIO_READ, u);
    __synchronize();
    transfer = 0;
    return rc;
}
int hx_map(vhandl_t *v, int len, int prot)
{
    if (failed || transfer || len <= 0 || len > PIX * (depth / 8) || (len & 4095) || (prot & 4))
        return EINVAL;
    return v_mapphys(v, draw, len);
}
int hx_unmap(vhandl_t *v) { return 0; }
int hx_fb_ctl(int cmd, void *arg)
{
    struct hx_mode m;
    struct hx_rect r;
    struct hx_cursor c;
    struct hx_color color;
    unsigned i;
    if (failed)
        return EIO;
    if (transfer)
        return EBUSY;
    hx_stats.video_under = V[7];
    switch (cmd) {
    case HX_INFO:
        m.bits = depth;
        m.page = draw == page[1];
        return copyout(&m, arg, sizeof(m)) ? EFAULT : 0;
    case HX_MODE:
        if (copyin(arg, &m, sizeof(m)))
            return EFAULT;
        if ((m.bits != 8 && m.bits != 16) || m.page > 1)
            return EINVAL;
        depth = m.bits;
        draw = page[m.page];
        return 0;
    case HX_SHOW:
        graphics = 1;
        return show(draw, depth);
    case HX_RETURN:
        hx_text();
        return 0;
    case HX_PALETTE:
        if (copyin(arg, &color, sizeof(color)))
            return EFAULT;
        if (color.index >= 256 || color.value > 0x3ffff)
            return EINVAL;
        PAL[color.index] = color.value;
        return 0;
    case HX_RECT:
        if (copyin(arg, &r, sizeof(r)))
            return EFAULT;
        return rect(draw, depth, &r);
    case HX_CURSOR:
        if (!accel)
            return ENOTTY;
        if (copyin(arg, &c, sizeof(c)))
            return EFAULT;
        if (c.x < -31 || c.x > 639 || c.y < -31 || c.y > 479 || c.show > 1 || c.replace > 1 ||
            (c.replace && (c.fg | c.bg) > 0xffffffu))
            return EINVAL;
        if (waitbits(CUR, 1, 0))
            return EIO;
        if (c.replace) {
            CUR[0] = 0;
            if (waitbits(CUR, 1, 0))
                return EIO;
            for (i = 0; i < 64; i++)
                CUR[64 + i] = c.bits[i];
            CUR[1] = c.fg;
            CUR[2] = c.bg;
        }
        CUR[0] =
            ((unsigned)c.x & 2047) | (((unsigned)c.y & 2047) << 11) | (c.show ? 0x80000000 : 0);
        return waitbits(CUR, 1, 0);
    }
    return ENOTTY;
}

/* Use libultra's NTSC mode directly. IPL3 has already initialized RDRAM. */
#include <ultra64.h>

void boot(void)
{
    OSViCommonRegs *c = &osViModeNtscLpn1.comRegs;
    OSViFieldRegs *f = &osViModeNtscLpn1.fldRegs[0];
    vu16 *fb = (vu16 *)PHYS_TO_K1(0x100000);
    int x, y;
    u32 first = osGetCount();

    for (y = 0; y < 240; ++y) {
        for (x = 0; x < 320; ++x) {
#ifdef BARS
            u32 b = x / 40;
            *fb++ = ((b & 4) ? 0xf800 : 0) | ((b & 2) ? 0x07c0 : 0) |
                    ((b & 1) ? 0x003e : 0) | 1;
#else
            *fb++ = ((x ^ y) & 32) ? 0x2eff : 0x212d;
#endif
        }
    }
    while (osGetCount() == first) {}
    IO_WRITE(VI_CONTROL_REG, 0);
    IO_WRITE(VI_ORIGIN_REG, 0x100000 + f->origin);
    IO_WRITE(VI_WIDTH_REG, c->width);
    IO_WRITE(VI_INTR_REG, f->vIntr);
    IO_WRITE(VI_CURRENT_REG, 0);
    IO_WRITE(VI_BURST_REG, c->burst);
    IO_WRITE(VI_V_SYNC_REG, c->vSync);
    IO_WRITE(VI_H_SYNC_REG, c->hSync);
    IO_WRITE(VI_LEAP_REG, c->leap);
    IO_WRITE(VI_H_START_REG, c->hStart);
    IO_WRITE(VI_V_START_REG, f->vStart);
    IO_WRITE(VI_V_BURST_REG, f->vBurst);
    IO_WRITE(VI_X_SCALE_REG, c->xScale);
    IO_WRITE(VI_Y_SCALE_REG, f->yScale);
    IO_WRITE(VI_CONTROL_REG, c->ctrl);
    for (;;) {}
}

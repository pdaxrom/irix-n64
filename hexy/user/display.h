/* IP63 has a single board and no SCSI controller. Report attached objects. */
#include <sys/statvfs.h>

static int display_item(inventory_t *p, void *arg)
{
    int t = p->inv_type, v = p->inv_state, unit = p->inv_unit;
    switch (p->inv_class) {
    case INV_PROCESSOR:
        if (t == INV_CPUCHIP)
            printf("CPU %d: HexyCore MIPS II BE (PRId 0x%x)\n", unit, v);
        if (t == INV_FPUCHIP)
            printf("FPU %d: COP1 FR=0 (IRR 0x%x)\n", unit, v);
        break;
    case INV_MEMORY:
        if (t == INV_MAIN_MB) {
            printf("Main memory size: %d Mbytes\n", v);
            if (verbose)
                printf("    RAM below VM limit: %d KiB, low 128 KiB reserved\n", v * 1024 - 512);
        }
        if (t == INV_DCACHE || t == INV_ICACHE)
            printf("%s cache size: %d Kbytes\n", t == INV_ICACHE ? "Instruction" : "Data",
                   v / 1024);
        break;
    case INV_IOBD:
        if (t == HX_BOARD)
            printf("HexyCore IP63 board: %d MHz, %d MiB installed\n", p->inv_controller, v);
        break;
    case INV_SERIAL:
        if (t == HX_UART)
            printf("Serial port %d: HexyCore UART %d 8N1\n", unit, v);
        break;
    case INV_BUS:
        if (t == HX_SPI)
            printf("Integral SD SPI controller %d\n", unit);
        break;
    case INV_DISK:
        if (t == HX_SD) {
            printf("SD disk sd%d: %u sectors\n", unit, (unsigned)v);
            if (verbose) {
                struct statvfs root;
                const char *mode = "";
                if (statvfs("/", &root) == 0)
                    mode = root.f_flag & ST_RDONLY ? " read-only" : " read-write";
                printf("    Root sd%dp%d, EFS%s\n", unit, p->inv_controller, mode);
            }
        }
        break;
    case INV_GRAPHICS:
        if (t == HX_FB) {
            printf("Graphics board: HexyCore fb%d, 640x480 %s\n", unit,
                   (v & 16) ? "8/16-bit" : "8-bit");
            if (verbose)
                printf("    Palette RGB666%s\n", (v & 64) ? ", Blitter DMA, cursor 32x32" : "");
        }
        break;
    case INV_MISC:
        if (t == HX_PS2)
            printf("Dual PS/2 controller\n");
        if (t == INV_MISC_PCKM)
            printf("PS/2 %s\n", v ? "Keyboard" : "Mouse");
        break;
    case INV_AUDIO:
        if (t == HX_PCM) {
            printf("Audio: HexyCore stereo PCM DMA, %d-bit DAC, playback\n", v);
            if (verbose) {
                extern void show_kdsp(int, int, const char *);
                printf("    U8/S16LE, 8-48 kHz, 32 KiB ring\n");
                show_kdsp(unit, verbose, "    IRIX Audio");
            }
        }
        break;
    case INV_NETWORK:
        if (t == INV_NET_ETHER && p->inv_controller == HX_TE) {
            printf("Integral Ethernet: te%d, RMII 10/100, PHY ID 0x%08x\n", unit, v);
            if (verbose) {
                printf("    MAC %02x:%02x:%02x:%02x:%02x:%02x", HX_MAC);
                if ((v & 0xfffffff0) == 0x001cc810)
                    printf(", RTL8201F");
                putchar('\n');
            }
        }
        break;
    default:
        fprintf(stderr, "Unknown type %d class %d\n", t, p->inv_class);
    }
    return 0;
}
static void display_all(void)
{
    if (scaninvent(display_item, 0) < 0) {
        perror("scaninvent");
        exit(127);
    }
}

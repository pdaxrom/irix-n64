#include "board-names.h"
/* Called by main on sthread0 after the early init table and spl0. */
void IP_BOARD(checkpoint)(void)
{
    extern void IP_BOOT(vm_report)(unsigned, unsigned);
    extern pfn_t global_freemem_calculate(int);
    volatile unsigned *page;
    unsigned start, soft, ticks;
    unsigned before;

#ifdef IP64
    /* The no-disk smoke test exercises K2 and both interrupt paths.
     * A real boot has no reason to allocate a test page or wait for ticks. */
    if (IP_BOARD(root_bytes) || IP_BOARD(usb_root)) {
        /* Arm PIF pre-NMI before the first writable root transaction. */
        IP_BOOT(irq_mask) |= SR_IBIT5;
        IP_BOARD(free_pages) = global_freemem_calculate(0);
        IP_BOARD(main_ready) = 1;
        return;
    }
#endif
    page = kvpalloc(1, VM_VM | VM_NOSLEEP, 0);
    if ((unsigned)page < (unsigned)K2BASE)
        panic(BOARD_NAME " cannot allocate K2 probe page");
    page[0] = 0x49503634;
    page[NBPP / sizeof(*page) - 1] = ~page[0];
    if (page[0] != 0x49503634 || page[NBPP / sizeof(*page) - 1] != ~0x49503634U)
        panic(BOARD_NAME " K2 readback failed");
    IP_BOARD(vm_probe) = (unsigned)page;
    kvpfree((void *)page, 1);

    soft = IP_BOARD(soft_irqs);
    ticks = IP_BOARD(compare_irqs);
    before = lbolt;
    start = get_r4k_counter();
    setsoftclock();
    while (IP_BOARD(soft_irqs) == soft || IP_BOARD(compare_irqs) - ticks < 2)
        if ((unsigned)(get_r4k_counter() - start) > COUNT_HZ)
            panic(BOARD_NAME " interrupt timeout");
    if ((unsigned)lbolt - before < 2)
        panic(BOARD_NAME " clock failed to advance");
    IP_BOARD(free_pages) = global_freemem_calculate(0);
    IP_BOARD(main_ready) = 1;
    IP_BOOT(vm_report)(IP_BOARD(free_pages), lbolt);
}

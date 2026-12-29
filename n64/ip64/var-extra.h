/* Optional compressed stores and swap on IP64. */
#if IP64_VAR_COMPRESS || IP64_ZRAM_KB
#include "varcomp.h"
#endif
#if IP64_VAR_COMPRESS
#define VC_START NBPC
static unsigned var_data_pages;
VC_STORE(varstore, VAR_BYTES - VC_START, VAR_BYTES / NBPC - 1,
         pages + 1, &var_data_pages);
#endif

int ip64_zblocks = IP64_ZRAM_KB * 1024 / BBSIZE;
#if IP64_ZRAM_KB
#include "zram.h"

static void
ip64_start_zram(void)
{
    extern int addkswap(char *, off_t, off_t, vnode_t **);
    vertex_hdl_t disk;
    vnode_t *vp;
    int error;
    if (hwgraph_block_device_add(hwgraph_root, "disk/zram", "iprd", &disk)
            != GRAPH_SUCCESS) panic("IP64 cannot register /hw/disk/zram");
    hwgraph_chmod(disk, 0600);
    ip64_zdev = vhdl_to_dev(disk);
    error = addkswap("/hw/disk/zram", 0, ip64_zblocks, &vp);
    if (error) panic("IP64 zram swap error %d", error);
    device_inventory_add(ip64_zdev, INV_DISK, INV_IP64_ZRAM, 0, 0, IP64_ZRAM_KB);
    printf("IP64 zram swap=%d KiB limit=%d KiB allocated=%d pages\n",
           IP64_ZRAM_KB, IP64_ZRAM_LIMIT_KB, ip64_zstats.pages);
}
#endif

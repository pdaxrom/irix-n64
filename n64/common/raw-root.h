/* fsck endpoint for the mounted root partition. biophysio handles
 * user buffers. Repairs are only allowed before A_REMOUNT. */
#include "../ip64/diskio.h"
static dev_t raw_root = NODEV;
int iprdstrategy(buf_t *);
static unsigned root_blocks(void);

void
REGISTER_RAW_ROOT(void)
{
    vertex_hdl_t raw;
    if (hwgraph_char_device_add(hwgraph_root, "rdisk/root", "iprd", &raw) != GRAPH_SUCCESS)
        panic("iprd cannot register raw root");
    hwgraph_chmod(raw, 0600);
    raw_root = vhdl_to_dev(raw);
}

int
iprdioctl(dev_t dev, int cmd, void *arg, int flags, cred_t *cr, int *rval)
{
    unsigned n;
    if (dev != raw_root) return ENXIO;
    if (cmd == IP64_ROOT_SIZE) {
        n = root_blocks();
        return copyout(&n, arg, sizeof n) ? EFAULT : 0;
    }
    if (cmd != IP64_ROOT_CHECK) return ENOTTY;
#if defined(IP64) || defined(IP63_SD_WRITE)
    if (!writer || !(flags & FWRITE) || remount || cr->cr_uid) return EPERM;
    checking = 1;
    return 0;
#else
    return EROFS;
#endif
}

static int
root_io(dev_t dev, uio_t *uio, int op)
{
    unsigned blocks = root_blocks();
    off_t start = uio->uio_offset / 512;
    if (dev != raw_root || !blocks || blocks > 0x7fffffff) return ENXIO;
#if defined(IP64) || defined(IP63_SD_WRITE)
    if (op == B_WRITE && (!checking || remount)) return EROFS;
#else
    if (op != B_READ) return EROFS;
#endif
    if (uio->uio_offset < 0 || uio->uio_offset % 512 || uio->uio_resid % 512)
        return EINVAL;
    if (start == blocks && op == B_READ) return 0;
    if (start >= blocks || uio->uio_resid / 512 > blocks - start) return ENOSPC;
    return biophysio(ROOT_STRATEGY, 0, rootdev, op, start, uio);
}

int iprdread(dev_t dev, uio_t *uio, cred_t *cr) { return root_io(dev, uio, B_READ); }
int iprdwrite(dev_t dev, uio_t *uio, cred_t *cr) { return root_io(dev, uio, B_WRITE); }

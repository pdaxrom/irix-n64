/* Included by the private IP64 copy of os/main.c. */
#include <sys/errno.h>
#include <sys/IP64.h>
extern unsigned ip64_root_bytes;
extern const char *ip64_usb_root;
extern int ip64_root_writable;
extern void ip64_register_raw_root(void);
extern void ip64_prepare_root(void);
extern void n64_stop(void), ip64_wait_for_init(void), ip64_root_report(unsigned, unsigned);

volatile unsigned ip64_mount_state, ip64_mount_free, ip64_init_pid;
/* The debugger can request a short read on a generated EFS fixture. */
char ip64_probe_path[16], ip64_probe_data[8];

static void
ip64_progress(unsigned state)
{
    ip64_mount_free = GLOBAL_FREEMEM_SNAP();
    ip64_mount_state = state;
    ip64_root_report(state, ip64_mount_free);
}

static void
ip64_before_root(void)
{
    dev_t dev = hwgraph_path_to_dev("/hw/disk/root");
    if (dev == NODEV || dev != rootdev)
        panic("IP64 missing hwgraph root disk");
    hwgraph_vertex_unref(dev_to_vhdl(dev));
    ip64_progress(0);
    ip64_register_raw_root();
    if (ip64_usb_root) {
        extern char arg_rootrw[];
        ip64_root_writable = !strcmp(arg_rootrw, "1");
        return;
    }
    if (!ip64_root_bytes) {
        ip64_progress(1);
        n64_stop();
    }
    ip64_prepare_root();
}

static void
ip64_after_root(void)
{
    if (!rootdir || rootdir->v_type != VDIR || rootvfs->vfs_dev != rootdev ||
        !(rootvfs->vfs_flag & VFS_RDONLY) || strcmp(rootfstype, "efs"))
        panic("IP64 invalid root mount");
    ip64_progress(2);
}

static void
ip64_after_hwgfs(void)
{
    vnode_t *vp;
    int error;
    ssize_t resid;

    ip64_progress(3);
    if (!ip64_probe_path[0]) {
        extern void ip64_mount_var(void);
        extern void ip64_mount_romfs(void);
        ip64_mount_var();
        ip64_mount_romfs();
        return;
    }

    /* Only the debugger's EFS fixture lacks init. On a normal root,
     * let IRIX icode perform the first lookup and exec of /etc/init. */
    error = lookupname(ip64_probe_path, UIO_SYSSPACE, FOLLOW, NULLVPP, &vp, NULL);
    if (error) panic("IP64 EFS lookup failed (%d)", error);
    error = vn_rdwr(UIO_READ, vp, ip64_probe_data, sizeof(ip64_probe_data),
                    0, UIO_SYSSPACE, 0, 0, sys_cred, &resid, NULL);
    VN_RELE(vp);
    if (error || resid == sizeof(ip64_probe_data))
        panic("IP64 EFS read failed (%d)", error);
    ip64_wait_for_init();
}

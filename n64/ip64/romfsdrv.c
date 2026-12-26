/* N64cart ROMFS on IRIX. The catalog and sector map stay stable across
 * reads. Only exclusive operations use the shared bounce buffer. */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/cred.h>
#include <sys/errno.h>
#include <sys/dirent.h>
#include <sys/file.h>
#include <sys/kabi.h>
#include <sys/kmem.h>
#include <sys/mount.h>
#include <sys/pathname.h>
#include <sys/sema.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/pvfs.h>
#include <sys/fs_subr.h>
#include <sys/ddi.h>
#include <string.h>
#include "cartstore.h"
#include "cart.h"

static int fstype;
static mrlock_t lock;
static bhv_desc_t mount_bhv;
static vnode_t *root;
static unsigned refs[CF_MAX];
static unsigned char *buffer;
static int failure;
static struct mounta args;
extern vnodeops_t fdfsvnodeops;
vnodeops_t cf_vnodeops;
extern vfsops_t cf_vfsops;

struct node {
    bhv_desc_t bhv;
    unsigned id;
};
#define ID(b) (((struct node *)BHV_PDATA(b))->id)
#define LOCK() mrupdate(&lock)
#define UNLOCK() mrunlock(&lock)

static int
error_of(int code)
{
    static int errors[] = {0, ENOENT, ENOSPC, EEXIST, ENAMETOOLONG, EBUSY,
                           EROFS, ENOTDIR, ENOTEMPTY, EINVAL, EIO, EISDIR};
    return code >= 0 && code <= CF_ISDIR ? errors[code] : EIO;
}

/* A shell that never accesses /romfs pays no allocation or SPI cost for
 * the full map. The early boot index remains usable after an I/O error. */
static int
load_store(void)
{
    unsigned bytes;
    if (failure || buffer) return failure;
    bytes = cf_bytes();
    buffer = kmem_alloc(bytes + CF_SECTOR, KM_SLEEP);
    failure = error_of(cf_start(buffer + CF_SECTOR));
    if (failure) {
        kmem_free(buffer, bytes + CF_SECTOR);
        buffer = NULL;
    }
    return failure;
}

/* Validate the entire map before EFS can dirty its superblock. The normal
 * read-only boot still loads the catalog lazily on first use of /romfs. */
void ip64_prepare_root(void)
{
    extern char arg_rootrw[];
    extern void ip64_enable_rw(void);
    if (strcmp(arg_rootrw,"1")) return;
    if (load_store() || !cf_root_writable()) {
        printf("IP64 rootrw unavailable, keeping EFS read-only\n");
        return;
    }
    ip64_enable_rw();
}

static vnode_t *
node_new(vfs_t *fs, unsigned id, int dir)
{
    struct node *n = kmem_zalloc(sizeof(*n), KM_SLEEP);
    vnode_t *v = vn_alloc(fs, dir ? VDIR : VREG, 0);
    n->id = id;
    bhv_desc_init(&n->bhv, n, v, &cf_vnodeops);
    vn_bhv_insert_initial(VN_BHV_HEAD(v), &n->bhv);
    VN_FLAGSET(v, VINACTIVE_TEARDOWN);
    refs[id]++;
    return v;
}

static int
inactive(bhv_desc_t *b, cred_t *cr)
{
    vnode_t *v = BHV_TO_VNODE(b);
    struct node *n = BHV_PDATA(b);
    LOCK();
    refs[n->id]--;
    UNLOCK();
    vn_bhv_remove(VN_BHV_HEAD(v), b);
    kmem_free(n, sizeof(*n));
    return VN_INACTIVE_NOCACHE;
}

static int
permit(unsigned id, cred_t *cr)
{
    struct cf_entry e;
    int error;
    if (ip64_root_bytes && id == ip64_root_slot) return EBUSY;
    if (cr->cr_uid) return EACCES;
    if (!ip64_flash_writable()) return EROFS;
    error = load_store();
    if (error) return error;
    error = error_of(cf_stat(id,&e));
    return error ? error : e.locked ? EROFS : 0;
}

static int
access_node(bhv_desc_t *b, int mode, cred_t *cr)
{
    int error = 0;
    /* Raw images can expose the contents of protected EFS files. */
    if (cr->cr_uid) return EACCES;
    if ((mode & VEXEC) && BHV_TO_VNODE(b)->v_type != VDIR) return EACCES;
    if (mode & VWRITE) {
        LOCK();
        error = load_store();
        if (!error) error = permit(ID(b), cr);
        UNLOCK();
    }
    return error;
}

static int
open_node(bhv_desc_t *b, vnode_t **vp, mode_t mode, cred_t *cr)
{
    return access_node(b, (mode & FWRITE) ? VWRITE : VREAD, cr);
}

static int
get_attr(bhv_desc_t *b, vattr_t *a, int flags, cred_t *cr)
{
    struct cf_entry e;
    int error;
    vnode_t *v = BHV_TO_VNODE(b);
    LOCK();
    error = error_of(cf_stat(ID(b),&e));
    UNLOCK();
    if (error) return error;
    a->va_mode = (e.dir ? 0500 : 0400) | (e.locked || !ip64_flash_writable() ? 0 : 0200);
    a->va_type = v->v_type;
    a->va_fsid = v->v_vfsp->vfs_dev;
    a->va_nodeid = ID(b) + 2;
    a->va_nlink = e.dir ? 2 : 1;
    a->va_uid = a->va_gid = a->va_rdev = 0;
    a->va_size = e.size;
    a->va_blksize = CF_SECTOR;
    a->va_nblocks = ((e.size + CF_SECTOR-1) / CF_SECTOR) * 8;
    a->va_atime.tv_sec = a->va_atime.tv_nsec = 0;
    a->va_ctime = a->va_mtime = a->va_atime;
    a->va_vcode = a->va_xflags = a->va_extsize = a->va_nextents = 0;
    a->va_anextents = a->va_projid = a->va_gencount = 0;
    return 0;
}

static int
resize(unsigned id, off_t size, cred_t *cr)
{
    int error = permit(id,cr);
    if (error) return error;
    if (size < 0 || size > ip64_rom_size) return EFBIG;
    return error_of(cf_truncate(id,(unsigned)size));
}

static int
set_attr(bhv_desc_t *b, vattr_t *a, int flags, cred_t *cr)
{
    int error;
    if (a->va_mask & ~(AT_SIZE | AT_TIMES | AT_UPDTIMES)) return EOPNOTSUPP;
    LOCK();
    error = (a->va_mask & AT_SIZE) ? resize(ID(b),a->va_size,cr) : permit(ID(b),cr);
    UNLOCK();
    return error;
}

static int
lookup(bhv_desc_t *b, char *name, vnode_t **vp, struct pathname *pn, int flags,
       vnode_t *rdir, cred_t *cr)
{
    unsigned id = ID(b);
    int error;
    struct cf_entry e;
    *vp = NULL;
    if (cr->cr_uid) return EACCES;
    LOCK();
    error = load_store();
    if (!error && !strcmp(name,"..")) {
        error = error_of(cf_stat(id,&e));
        if (!error) id = e.parent;
    } else if (!error && *name && strcmp(name,"."))
        error = error_of(cf_find(id,name,&id));
    if (!error) error = error_of(cf_stat(id,&e));
    if (!error) {
        if (id) *vp = node_new(root->v_vfsp,id,e.dir);
        else { VN_HOLD(root); *vp = root; }
    }
    UNLOCK();
    return error;
}

static int
make_node(bhv_desc_t *b, char *name, vattr_t *a, int excl, int mode,
          vnode_t **vp, cred_t *cr, int dir)
{
    int error;
    unsigned id;
    struct cf_entry e;
    if (!dir && *vp) { VN_RELE(*vp); *vp = NULL; }
    if (!dir && a->va_type != VREG) return EINVAL;
    LOCK();
    error = load_store();
    if (!error) {
        error = error_of(cf_find(ID(b),name,&id));
        if (error == ENOENT) {
            error = permit(ID(b),cr);
            if (!error) error = error_of(cf_create(ID(b),name,dir,&id));
        } else if (!error) {
            if (dir || (excl & VEXCL)) error = EEXIST;
            else if (cf_stat(id,&e) || e.dir) error = EISDIR;
            else if (a->va_mask & AT_SIZE) error = resize(id,a->va_size,cr);
            else if (mode & VWRITE) error = permit(id,cr);
        }
        if (!error) *vp = node_new(root->v_vfsp,id,dir);
    }
    UNLOCK();
    return error;
}

static int
create(bhv_desc_t *b, char *name, vattr_t *a, int excl, int mode,
       vnode_t **vp, cred_t *cr)
{
    return make_node(b,name,a,excl,mode,vp,cr,0);
}

static int
make_dir(bhv_desc_t *b, char *name, vattr_t *a, vnode_t **vp, cred_t *cr)
{
    return make_node(b,name,a,VEXCL,VWRITE,vp,cr,1);
}

static int
unlink_node(bhv_desc_t *b, char *name, cred_t *cr, int dir)
{
    unsigned id;
    int error;
    struct cf_entry e;
    LOCK();
    error = permit(ID(b),cr);
    if (!error) error = error_of(cf_find(ID(b),name,&id));
    if (!error) error = error_of(cf_stat(id,&e));
    if (!error && e.dir != dir) error = dir ? ENOTDIR : EISDIR;
    if (!error && refs[id]) error = EBUSY;
    if (!error) error = error_of(cf_delete(id));
    UNLOCK();
    return error;
}

static int remove_file(bhv_desc_t *b, char *name, cred_t *cr)
{ return unlink_node(b,name,cr,0); }

static int remove_dir(bhv_desc_t *b, char *name, vnode_t *cwd, cred_t *cr)
{ return unlink_node(b,name,cr,1); }

static int
move_node(bhv_desc_t *b, char *name, vnode_t *to, char *dest,
          struct pathname *pn, cred_t *cr)
{
    int error;
    unsigned id, parent;
    if (to->v_vfsp != root->v_vfsp) return EXDEV;
    parent = ID(to->v_fbhv);
    LOCK();
    error = permit(ID(b),cr);
    if (!error) error = permit(parent,cr);
    if (!error) error = error_of(cf_find(ID(b),name,&id));
    if (!error) error = error_of(cf_rename(id,parent,dest));
    UNLOCK();
    return error;
}

static int
read_dir(bhv_desc_t *b, uio_t *u, cred_t *cr, int *eof)
{
    struct cf_entry e;
    unsigned pos, id, limit, bytes;
    int error, first = 1;
    char *name;
    int (*fmt)(void *, ino_t, off_t, char *);
    fmt = GETDENTS_ABI(get_current_abi(),u) == ABI_IRIX5 ? irix5_fs_fmtdirent : fs_fmtdirent;
    if (u->uio_offset < 0 || u->uio_offset > CF_MAX+2) return EINVAL;
    pos = u->uio_offset;
    LOCK();
    error = load_store();
    limit = cf_count()+2;
    while (!error && pos < limit) {
        id = ID(b);
        if (!pos) name = ".";
        else if (pos == 1) {
            if (cf_stat(id,&e)) { error = EIO; break; }
            id = e.parent;
            name = "..";
        } else {
            id = pos-2;
            if (id < 3 || cf_stat(id,&e) || e.parent != ID(b)) { ++pos; continue; }
            name = e.name;
        }
        bytes = fmt(buffer,id+2,pos+1,name);
        if (bytes > u->uio_resid) {
            if (first) error = EINVAL;
            break;
        }
        error = uiomove(buffer,bytes,UIO_READ,u);
        u->uio_offset = ++pos;
        first = 0;
    }
    if (eof) *eof = pos >= limit;
    UNLOCK();
    return error;
}

static int
read_data(bhv_desc_t *b, uio_t *u, int flags, cred_t *cr, struct flid *fl)
{
    int error = 0;
    unsigned n, size;
    unsigned char *data;
    if (BHV_TO_VNODE(b)->v_type == VDIR) return EISDIR;
    if (u->uio_offset < 0) return EINVAL;
    if (!u->uio_resid) return 0;
    size = MIN(u->uio_resid,CF_SECTOR);
    data = kmem_alloc(size, KM_SLEEP);
    mraccess(&lock);
    while (!error && u->uio_resid && u->uio_offset < ip64_rom_size) {
        n = MIN(u->uio_resid,size);
        error = error_of(cf_transfer(ID(b),u->uio_offset,data,&n,0));
        if (error || !n) break;
        error = uiomove(data,n,UIO_READ,u);
    }
    UNLOCK();
    kmem_free(data,size);
    return error;
}

static int
write_data(bhv_desc_t *b, uio_t *u, int flags, cred_t *cr, struct flid *fl)
{
    struct cf_entry e;
    int error;
    unsigned n;
    uio_t copy;
    iovec_t iov;
    LOCK();
    error = permit(ID(b),cr);
    if (!error && (flags & IO_APPEND)) {
        error = error_of(cf_stat(ID(b),&e));
        if (!error) u->uio_offset = e.size;
    }
    if (error || !u->uio_resid) {
        UNLOCK();
        return error;
    }
    cf_begin_write();
    while (!error && u->uio_resid) {
        if (u->uio_offset < 0 || u->uio_offset >= ip64_rom_size) { error = EFBIG; break; }
        if (!u->uio_iovcnt) { error = EINVAL; break; }
        if (!u->uio_iov->iov_len) { u->uio_iov++; u->uio_iovcnt--; continue; }
        iov = *u->uio_iov;
        copy = *u;
        copy.uio_iov = &iov;
        copy.uio_iovcnt = 1;
        n = MIN(iov.iov_len,CF_SECTOR - ((unsigned)u->uio_offset % CF_SECTOR));
        n = MIN(n,u->uio_resid);
        error = uiomove(buffer,n,UIO_WRITE,&copy);
        if (error) break;
        error = error_of(cf_transfer(ID(b),u->uio_offset,buffer,&n,1));
        if (n) uioskip(u,n);
        else if (!error) error = EIO;
    }
    if (cf_end_write()) error = EIO;
    UNLOCK();
    return error;
}

static int sync_fs(bhv_desc_t *b, int flags, cred_t *cr)
{
    int error;
    LOCK();
    error = buffer ? error_of(cf_sync()) : failure;
    UNLOCK();
    return error;
}

static int sync_node(bhv_desc_t *b, int flags, cred_t *cr, off_t lo, off_t hi)
{ return sync_fs(b,flags,cr); }

static int seek_node(bhv_desc_t *b, off_t old, off_t *pos)
{ return *pos < 0 ? EINVAL : 0; }

static int same_node(bhv_desc_t *a, vnode_t *b)
{ return BHV_TO_VNODE(a)->v_vfsp == b->v_vfsp && ID(a) == ID(b->v_fbhv); }

static int mount_fs(vfs_t *fs, vnode_t *v, struct mounta *u, char *attr, cred_t *cr)
{
    int dev;
    if (u != &args || root) return EBUSY;
    if (v->v_type != VDIR) return ENOTDIR;
    dev = getudev();
    if (dev == -1) return ENOSPC;
    vfs_insertbhv(fs,&mount_bhv,&cf_vfsops,fs);
    fs->vfs_fstype = fstype;
    fs->vfs_dev = makedevice(dev,0);
    fs->vfs_fsid.val[0] = fs->vfs_dev;
    fs->vfs_fsid.val[1] = fstype;
    fs->vfs_bsize = CF_SECTOR;
    root = node_new(fs,0,1);
    VN_FLAGSET(root,VROOT);
    return 0;
}

static int fsroot(bhv_desc_t *b, vnode_t **out)
{ VN_HOLD(root); *out = root; return 0; }

static int fsstats(bhv_desc_t *b, struct statvfs *s, vnode_t *v)
{
    unsigned i;
    int error;
    struct cf_entry e;
    LOCK();
    error = load_store();
    if (!error) {
        bzero(s,sizeof(*s));
        s->f_bsize = s->f_frsize = CF_SECTOR;
        s->f_blocks = ip64_rom_size / CF_SECTOR;
        s->f_bfree = s->f_bavail = cf_free() / CF_SECTOR;
        s->f_files = cf_count() - 3;
        for (i = 3; i < cf_count(); ++i) if (cf_stat(i,&e)) s->f_ffree++;
        s->f_favail = s->f_ffree;
        s->f_fsid = root->v_vfsp->vfs_dev;
        s->f_flag = vf_to_stf(root->v_vfsp->vfs_flag);
        s->f_namemax = CF_NAMES-1;
        strcpy(s->f_basetype,"romfs");
        strcpy(s->f_fstr,"/romfs");
    }
    UNLOCK();
    return error;
}

vfsops_t cf_vfsops = {
    BHV_IDENTITY_INIT_POSITION(VFS_POSITION_BASE),
    mount_fs, fs_nosys, fs_nosys, fs_dounmount, fs_nosys, fsroot, fsstats,
    sync_fs, fs_nosys, fs_nosys, fs_realvfsops, fs_import, fs_quotactl
};

void cf_init(struct vfssw *sw, int type)
{
    fstype = type;
    mrinit(&lock,"cartfs");
    /* Use the IRIX pseudo-filesystem defaults for unsupported methods. */
    cf_vnodeops = fdfsvnodeops;
    cf_vnodeops.vop_open = open_node;
    cf_vnodeops.vop_close = (vop_close_t)fs_noerr;
    cf_vnodeops.vop_access = access_node;
    cf_vnodeops.vop_read = read_data;
    cf_vnodeops.vop_write = write_data;
    cf_vnodeops.vop_getattr = get_attr;
    cf_vnodeops.vop_setattr = set_attr;
    cf_vnodeops.vop_lookup = lookup;
    cf_vnodeops.vop_create = create;
    cf_vnodeops.vop_remove = remove_file;
    cf_vnodeops.vop_mkdir = make_dir;
    cf_vnodeops.vop_rmdir = remove_dir;
    cf_vnodeops.vop_rename = move_node;
    cf_vnodeops.vop_readdir = read_dir;
    cf_vnodeops.vop_inactive = inactive;
    cf_vnodeops.vop_seek = seek_node;
    cf_vnodeops.vop_cmp = same_node;
    cf_vnodeops.vop_fsync = sync_node;
    cf_vnodeops.vop_attr_get = (vop_attr_get_t)fs_nosys;
}

void ip64_mount_romfs(void)
{
    int error;
    rval_t rv;
    if (!ip64_rom_size) return;
    args.dir = "/romfs";
    args.spec = "N64cart";
    args.flags = MS_DATA | MS_NOSUID;
    args.fstype = (char *)(__psint_t)fstype;
    error = cmount(&args,&rv,NULL,UIO_SYSSPACE);
    if (error && error != ENOENT) printf("IP64 /romfs mount error %d\n",error);
    if (!error) printf("IP64 /romfs mounted\n");
}

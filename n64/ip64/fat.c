/* IRIX VFS and vnode interfaces to ReBSD FAT16/FAT32. Each mount has
 * its own lock, block device, free-space accounting and live vnode list. */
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
#include <sys/buf.h>
#include <sys/capability.h>
#include <sys/stat.h>
#include <fs/specfs/spec_lsnode.h>
#include <string.h>
#include "fatmount.h"

#define ROOTINO 2
#define MAXNAMLEN 255
#define IFMT S_IFMT
#define IFREG S_IFREG
#define FSI_UNKNOWN 0xffffffffu
struct fat_mount;
static int write_info(struct fat_mount *, unsigned, unsigned);
#include <fs/fat/fat_vfs.c>

extern vnodeops_t fdfsvnodeops;
vnodeops_t ipfat_vnodeops;
extern vfsops_t ipfat_vfsops;
static int fstype;

struct orphan {
    struct inode ip;
    struct orphan *next;
};

struct volume {
    struct fat_mount fat;
    struct ipfat_args args;
    struct orphan *orphans;
    struct fat_lfn scan;
    unsigned short utf16[MAXNAMLEN];
    bhv_desc_t bhv;
    mutex_t lock;
    vnode_t *root, *device;
    struct node *nodes;
    /* fs_fmtdirent can store 64-bit inode numbers and offsets. */
    __uint64_t dirbuf[(MAXNAMLEN + 64 + 7) / 8];
};
struct node {
    bhv_desc_t bhv;
    struct volume *vol;
    struct node *next;
    ino_t ino;
};
#define NODE(b) ((struct node *)BHV_PDATA(b))
#define LOCK(m) mutex_lock(&(m)->lock, PZERO)
#define UNLOCK(m) mutex_unlock(&(m)->lock)
#define ISDIR(id) ((id) == ROOTINO || (id) >= FAT_DIR_INO_BASE)

static int
referenced(struct volume *m, ino_t ino)
{
    struct node *n;
    for (n = m->nodes; n; n = n->next)
        if (n->ino == ino) return 1;
    return 0;
}

static void
relocate(struct volume *m, ino_t old, ino_t newino)
{
    struct node *n;
    for (n = m->nodes; n; n = n->next)
        if (n->ino == old) n->ino = newino;
}

static vnode_t *
new_node(struct volume *m, vfs_t *fs, ino_t ino)
{
    struct node *n;
    vnode_t *v;
    if (ino == ROOTINO && m->root) {
        VN_HOLD(m->root);
        return m->root;
    }
    n = kmem_zalloc(sizeof(*n), KM_SLEEP);
    n->vol = m;
    n->ino = ino;
    n->next = m->nodes;
    m->nodes = n;
    v = vn_alloc(fs, ISDIR(ino) ? VDIR : VREG, 0);
    bhv_desc_init(&n->bhv, n, v, &ipfat_vnodeops);
    vn_bhv_insert_initial(VN_BHV_HEAD(v), &n->bhv);
    VN_FLAGSET(v, VINACTIVE_TEARDOWN);
    return v;
}

static int
inactive(bhv_desc_t *b, cred_t *cr)
{
    struct node *n = NODE(b), **p;
    struct volume *m = n->vol;
    struct orphan **q, *o;
    LOCK(m);
    for (p = &m->nodes; *p != n; p = &(*p)->next) ;
    *p = n->next;
    for (q = &m->orphans; (o = *q) != NULL; q = &o->next) {
        if (o->ip.i_number != n->ino) continue;
        if (!referenced(m, n->ino)) {
            *q = o->next;
            if (o->ip.i_addr[0] && fat_chain_free(&m->fat, o->ip.i_addr[0]))
                printf("ipfat: failed to free unlinked file chain\n");
            kmem_free(o, sizeof(*o));
        }
        break;
    }
    UNLOCK(m);
    vn_bhv_remove(VN_BHV_HEAD(BHV_TO_VNODE(b)), b);
    kmem_free(n, sizeof(*n));
    return VN_INACTIVE_NOCACHE;
}

static int
entry_ino(struct fat_mount *f, const unsigned char *e, unsigned sector,
          unsigned slot, ino_t *ino)
{
    struct fat_dirent d;
    unsigned c;
    if (!(e[11] & FAT_ATTR_DIRECTORY)) return fat_file_ino(sector, slot, ino);
    fat_dirent_parse(&d, e);
    c = fat_dirent_cluster(f, &d);
    if (!fat_cluster_valid(&f->fm_volume, c)) return EIO;
    *ino = fat_directory_ino(c);
    return 0;
}

/* Reload by directory slot so concurrent opens see extensions and truncates. */
static int
load(struct volume *m, ino_t ino, struct inode *ip)
{
    struct fat_dirent d;
    struct orphan *o;
    unsigned sector, slot;
    unsigned char e[32];
    int error;
    for (o = m->orphans; o; o = o->next)
        if (o->ip.i_number == ino) { *ip = o->ip; return 0; }
    ip->i_saved = NULL;
    ip->volume = &m->fat;
    ip->i_number = ino;
    ip->i_size = 0;
    if (ISDIR(ino)) {
        ip->i_mode = S_IFDIR | (m->fat.fm_read_only ? 0555 : 0777);
        ip->i_addr[0] = ino == ROOTINO ? m->fat.fm_volume.fv_root_cluster :
                        (unsigned)ino & FAT_DIR_CLUSTER_MASK;
        return 0;
    }
    error = fat_file_location(ino, &sector, &slot);
    if (!error) error = fat_entry_read(&m->fat, sector, slot, e);
    if (error) return error;
    if (!fat_dirent_is_visible(e) || (e[11] & FAT_ATTR_DIRECTORY)) return ENOENT;
    fat_dirent_parse(&d, e);
    ip->i_addr[0] = fat_dirent_cluster(&m->fat, &d);
    if (d.fd_size && !fat_cluster_valid(&m->fat.fm_volume, ip->i_addr[0])) return EIO;
    ip->i_size = d.fd_size;
    ip->i_mode = S_IFREG | (m->fat.fm_read_only || (d.fd_attr & FAT_ATTR_READ_ONLY)
                             ? 0444 : 0666);
    return 0;
}

struct match {
    char *name;
    int exact;
    unsigned len, sector, slot;
    ino_t ino;
    unsigned char entry[32];
    unsigned nlong, slots[20];
};

static int
match_entry(struct fat_mount *f, const unsigned char *e, unsigned sector,
            unsigned slot, const char *name, unsigned len, void *arg)
{
    struct match *a = arg;
    char alias[13];
    int error;
    if (!fat_ascii_name_equal(a->name, a->len, name, len)) {
        int size = fat_short_name(e, alias, sizeof alias);
        if (size < 0 || !fat_ascii_name_equal(a->name, a->len, alias, size)) return 0;
    }
    a->exact = !strcmp(a->name, name);
    a->sector = sector;
    a->slot = slot;
    bcopy(e, a->entry, sizeof a->entry);
    a->nlong = f->fm_lfn->fl_count;
    bcopy(f->fm_lfn->fl_slots, a->slots, a->nlong * sizeof(unsigned));
    error = entry_ino(f, e, sector, slot, &a->ino);
    return error ? error : FAT_SCAN_FOUND;
}

static int
find(struct node *n, char *name, struct match *a)
{
    int error;
    if (!ISDIR(n->ino)) return ENOTDIR;
    if (!*name || !strcmp(name, ".")) { a->ino = n->ino; return 0; }
    if (!strcmp(name, "..")) return fat_parent_ino(&n->vol->fat, n->ino, &a->ino);
    a->name = name;
    a->len = strlen(name);
    if (a->len > MAXNAMLEN) return ENAMETOOLONG;
    error = fat_scan_directory(&n->vol->fat, n->ino, match_entry, a);
    return error == FAT_SCAN_FOUND ? 0 : error ? error : ENOENT;
}

/* FAT stores no POSIX owner. Use EFS's credential and capability rules
 * against the uid, gid and mask for this mount. Media write protection
 * and the FAT read-only bit are checked independently of privileges. */
static int
permitted(struct volume *m, int mode, cred_t *cr)
{
    unsigned mask = m->args.mask;
    if ((mode & VWRITE) && m->fat.fm_read_only) return EROFS;
    if (!mask) return 0;
    if (cr->cr_uid != m->args.uid) {
        mask <<= 3;
        if (!groupmember(m->args.gid, cr)) mask <<= 3;
    }
    mode &= mask;
    if (((mode & VWRITE) && !_CAP_CRABLE(cr, CAP_DAC_WRITE)) ||
        ((mode & VREAD) && !_CAP_CRABLE(cr, CAP_DAC_READ_SEARCH)) ||
        ((mode & VEXEC) && !_CAP_CRABLE(cr, CAP_DAC_EXECUTE))) return EACCES;
    return 0;
}

static int
lookup(bhv_desc_t *b, char *name, vnode_t **vp, struct pathname *pn, int flags,
       vnode_t *rdir, cred_t *cr)
{
    struct volume *m = NODE(b)->vol;
    struct match a;
    int error;
    *vp = NULL;
    error = permitted(m, VEXEC, cr);
    if (error) return error;
    LOCK(m);
    error = find(NODE(b), name, &a);
    if (!error) *vp = new_node(m, BHV_TO_VNODE(b)->v_vfsp, a.ino);
    UNLOCK(m);
    return error;
}

#include "vfat.h"

static int
access_node(bhv_desc_t *b, int mode, cred_t *cr)
{
    struct volume *m = NODE(b)->vol;
    struct inode ip;
    int error;
    if ((mode & VEXEC) && !ISDIR(NODE(b)->ino)) return EACCES;
    error = permitted(m, mode, cr);
    if (error || !(mode & VWRITE)) return error;
    LOCK(m);
    error = load(m, NODE(b)->ino, &ip);
    if (!error && !(ip.i_mode & 0222)) error = EACCES;
    UNLOCK(m);
    return error;
}

static int open_node(bhv_desc_t *b, vnode_t **vp, mode_t mode, cred_t *cr)
{ return access_node(b, (mode & FWRITE ? VWRITE : 0) | (mode & FREAD ? VREAD : 0), cr); }

static int
get_attr(bhv_desc_t *b, vattr_t *a, int flags, cred_t *cr)
{
    struct volume *m = NODE(b)->vol;
    struct inode ip;
    vnode_t *v = BHV_TO_VNODE(b);
    int error;
    LOCK(m);
    error = load(m, NODE(b)->ino, &ip);
    UNLOCK(m);
    if (error) return error;
    a->va_mode = ip.i_mode & 0777 & ~m->args.mask;
    a->va_type = v->v_type;
    a->va_fsid = v->v_vfsp->vfs_dev;
    a->va_nodeid = ip.i_number;
    a->va_nlink = v->v_type == VDIR ? 2 : ip.i_saved ? 0 : 1;
    a->va_uid = m->args.uid;
    a->va_gid = m->args.gid;
    a->va_rdev = 0;
    a->va_size = ip.i_size;
    a->va_blksize = v->v_vfsp->vfs_bsize;
    a->va_nblocks = (ip.i_size + 511) >> 9;
    a->va_atime.tv_sec = a->va_atime.tv_nsec = 0;
    a->va_ctime = a->va_mtime = a->va_atime;
    a->va_vcode = a->va_xflags = a->va_extsize = a->va_nextents = 0;
    a->va_anextents = a->va_projid = a->va_gencount = 0;
    return 0;
}

static int
set_attr(bhv_desc_t *b, vattr_t *a, int flags, cred_t *cr)
{
    struct volume *m = NODE(b)->vol;
    struct inode ip;
    int error = permitted(m, VWRITE, cr);
    if (error) return error;
    if (a->va_mask & ~(AT_SIZE | AT_TIMES | AT_UPDTIMES)) return EOPNOTSUPP;
    LOCK(m);
    error = load(m, NODE(b)->ino, &ip);
    if (!error && !(ip.i_mode & 0222)) error = EACCES;
    if (!error && (a->va_mask & AT_SIZE)) error = fat_truncate(&ip, a->va_size, 0);
    UNLOCK(m);
    return error;
}

static int
make_node(bhv_desc_t *b, char *name, vattr_t *a, int excl, int mode,
          vnode_t **vp, cred_t *cr, int dir)
{
    struct node *n = NODE(b);
    struct volume *m = n->vol;
    struct fat_mount *f = &m->fat;
    struct match hit;
    struct inode ip;
    unsigned c = 0;
    int error;
    if (!dir && *vp) { VN_RELE(*vp); *vp = NULL; }
    if (!dir && a->va_type != VREG) return EINVAL;
    error = permitted(m, VEXEC, cr);
    if (error) return error;
    LOCK(m);
    error = find(n, name, &hit);
    if (error == ENOENT) {
        error = permitted(m, VWRITE, cr);
        if (!error && dir) {
            error = fat_cluster_alloc(f, 1, &c);
            if (!error) error = fat_directory_initialize(f, c,
                n->ino == ROOTINO ? 0 : n->ino & FAT_DIR_CLUSTER_MASK);
        }
        if (!error) error = insert_name(n, name, dir, c, NULL, 0, &hit);
        if (error && c) (void)fat_cluster_release(f, c);
        if (!error) {
            if (dir) hit.ino = fat_directory_ino(c);
            else error = fat_file_ino(hit.sector, hit.slot, &hit.ino);
        }
    } else if (!error) {
        if (dir || (excl & VEXCL)) error = EEXIST;
        else if (ISDIR(hit.ino)) error = EISDIR;
        else if ((mode & VWRITE) || (a->va_mask & AT_SIZE)) {
            error = permitted(m, mode | VWRITE, cr);
            if (!error) error = load(m, hit.ino, &ip);
            if (!error && !(ip.i_mode & 0222)) error = EACCES;
            if (!error && (a->va_mask & AT_SIZE)) error = fat_truncate(&ip, a->va_size, 0);
        }
    }
    if (!error) *vp = new_node(m, BHV_TO_VNODE(b)->v_vfsp, hit.ino);
    UNLOCK(m);
    return error;
}

static int create(bhv_desc_t *b, char *s, vattr_t *a, int ex, int mode,
                  vnode_t **vp, cred_t *cr)
{ return make_node(b, s, a, ex, mode, vp, cr, 0); }
static int make_dir(bhv_desc_t *b, char *s, vattr_t *a, vnode_t **vp, cred_t *cr)
{ return make_node(b, s, a, VEXCL, VWRITE, vp, cr, 1); }

/* Directory slots in FAT metadata sectors can never be file inodes.
 * Use those numbers for open files that lose their last name. Preserve
 * their cluster chains until all live vnodes have gone inactive. */
static int
can_remove(struct node *parent, struct inode *ip, ino_t *saved)
{
    struct volume *m = parent->vol;
    struct fat_volume *v = &m->fat.fm_volume;
    unsigned first, i;
    *saved = 0;
    if (!(ip->i_mode & 0222)) return EACCES;
    if (ISDIR(ip->i_number)) {
        if (referenced(m, ip->i_number)) return EBUSY;
        return fat_directory_is_empty(&m->fat, ip->i_number, ip->i_addr[0],
            parent->ino == ROOTINO ? v->fv_root_cluster : parent->ino & FAT_DIR_CLUSTER_MASK,
            parent->ino == ROOTINO);
    }
    if (!referenced(m, ip->i_number)) return 0;
    first = v->fv_type == FAT_TYPE_16 ? v->fv_root_dir_start : v->fv_data_start;
    for (i = ROOTINO+1; i < FAT_FILE_INO_BASE + first * FAT_DIRENTS_PER_SECTOR; ++i) {
        if (referenced(m, i)) continue;
        *saved = i;
        return 0;
    }
    return EBUSY;
}

static int
retire(struct volume *m, struct inode *ip, ino_t saved)
{
    struct orphan *o;
    if (!saved)
        return ip->i_addr[0] ? fat_chain_free(&m->fat, ip->i_addr[0]) : 0;
    o = kmem_alloc(sizeof(*o), KM_SLEEP);
    o->ip = *ip;
    o->ip.i_number = saved;
    o->ip.i_saved = &o->ip;
    o->next = m->orphans;
    m->orphans = o;
    relocate(m, ip->i_number, saved);
    return 0;
}

static int
special(char *s)
{
    return !*s || !strcmp(s, ".") || !strcmp(s, "..");
}

static int
remove_name(bhv_desc_t *b, char *name, int dir, cred_t *cr)
{
    struct node *n = NODE(b);
    struct volume *m = n->vol;
    struct match hit;
    struct inode ip;
    ino_t saved;
    int error = permitted(m, VWRITE | VEXEC, cr);
    if (error) return error;
    if (special(name)) return EINVAL;
    LOCK(m);
    error = find(n, name, &hit);
    if (!error && !!ISDIR(hit.ino) != dir) error = dir ? ENOTDIR : EISDIR;
    if (!error) error = load(m, hit.ino, &ip);
    if (!error) error = can_remove(n, &ip, &saved);
    if (!error) error = fat_entry_delete_at(&m->fat, hit.sector, hit.slot, dir);
    if (!error) {
        error = erase_long(m, &hit);
        if (retire(m, &ip, saved)) error = EIO;
    }
    UNLOCK(m);
    return error;
}

static int remove_file(bhv_desc_t *b, char *s, cred_t *cr)
{ return remove_name(b, s, 0, cr); }
static int remove_dir(bhv_desc_t *b, char *s, vnode_t *cwd, cred_t *cr)
{ return remove_name(b, s, 1, cr); }

/* Walk the new parent's ancestry before making a directory reachable.
 * Detect existing loops in the on-disk ".." links as well. */
static int
check_move(struct node *from, struct node *to, ino_t dir)
{
    struct fat_mount *f = &from->vol->fat;
    ino_t p = to->ino, checkpoint = p;
    unsigned steps = 0, span = 1;
    int error;
    while (p != ROOTINO) {
        if (p == dir) return EINVAL;
        error = fat_parent_ino(f, p, &p);
        if (error) return error;
        if (p == checkpoint) return EIO;
        if (++steps == span) {
            checkpoint = p;
            span *= 2;
            steps = 0;
        }
    }
    return fat_directory_validate(f, dir & FAT_DIR_CLUSTER_MASK,
        from->ino == ROOTINO ? f->fm_volume.fv_root_cluster : from->ino & FAT_DIR_CLUSTER_MASK,
        from->ino == ROOTINO);
}

static int
set_parent(struct volume *m, unsigned cluster, ino_t parent)
{
    unsigned sector = fat_cluster_first_sector(&m->fat.fm_volume, cluster);
    unsigned char entry[32];
    int error = fat_entry_read(&m->fat, sector, 1, entry);
    if (error) return error;
    fat_dirent_set_cluster_size(entry,
        parent == ROOTINO ? 0 : parent & FAT_DIR_CLUSTER_MASK, 0);
    return put_slot(m, sector * FAT_DIRENTS_PER_SECTOR + 1, entry);
}

/* Hold the volume mutex across both lookups, the metadata changes and
 * the live vnode updates. Replacing a name reuses its slots so that a
 * full FAT16 root can still accept a replacement. */
static int
rename_locked(struct node *from, char *name, struct node *to, char *dest)
{
    struct volume *m = from->vol;
    struct match src, dst;
    struct inode ip, victim;
    unsigned char entry[32];
    ino_t saved = 0;
    int dir, reparent, replace, keep_alias = 0, error, undo;

    error = find(from, name, &src);
    if (error) return error;
    error = load(m, src.ino, &ip);
    if (error) return error;
    if (!(ip.i_mode & 0222)) return EACCES;
    dir = ISDIR(src.ino);
    reparent = dir && from->ino != to->ino;
    if (reparent && (error = check_move(from, to, src.ino))) return error;

    error = find(to, dest, &dst);
    if (error && error != ENOENT) return error;
    replace = !error;
    if (replace && src.ino == dst.ino) {
        if (src.sector != dst.sector || src.slot != dst.slot) return EIO;
        if (!strcmp(name, dest) || dst.exact) return 0;
        /* Change the VFAT spelling while keeping the existing 8.3 alias. */
        keep_alias = 1;
        replace = 0;
    }
    if (replace) {
        if (!!ISDIR(dst.ino) != dir) return dir ? ENOTDIR : EISDIR;
        error = load(m, dst.ino, &victim);
        if (error) return error;
        if (ip.i_addr[0] && ip.i_addr[0] == victim.i_addr[0]) return EIO;
        error = can_remove(to, &victim, &saved);
        if (error) return error;
        /* Keep the target's short alias, case flags and VFAT checksum. */
        bcopy(src.entry, entry, sizeof entry);
        bcopy(dst.entry, entry, 11);
        entry[12] = dst.entry[12];
        error = put_slot(m, dst.sector * FAT_DIRENTS_PER_SECTOR + dst.slot, entry);
    } else {
        error = insert_name(to, dest, dir, ip.i_addr[0], src.entry, keep_alias, &dst);
    }
    if (error) return error;
    if (!dir) error = fat_file_ino(dst.sector, dst.slot, &dst.ino);
    if (reparent) error = set_parent(m, ip.i_addr[0], to->ino);
    if (!error) error = fat_entry_delete_at(&m->fat, src.sector, src.slot, dir);
    if (error) {
        if (reparent && set_parent(m, ip.i_addr[0], from->ino)) error = EIO;
        if (replace)
            undo = put_slot(m, dst.sector * FAT_DIRENTS_PER_SECTOR + dst.slot, dst.entry);
        else {
            undo = fat_entry_delete_at(&m->fat, dst.sector, dst.slot, dir);
            if (!undo) undo = erase_long(m, &dst);
        }
        return undo ? EIO : error;
    }
    error = erase_long(m, &src);
    if (replace && retire(m, &victim, saved)) error = EIO;
    if (!dir) relocate(m, src.ino, dst.ino);
    return error;
}

static int
move_node(bhv_desc_t *b, char *s, vnode_t *to, char *dest, struct pathname *pn, cred_t *cr)
{
    struct volume *m = NODE(b)->vol;
    int error;
    if (to->v_vfsp != BHV_TO_VNODE(b)->v_vfsp) return EXDEV;
    if (special(s) || special(dest)) return EINVAL;
    error = permitted(m, VWRITE | VEXEC, cr);
    if (error) return error;
    LOCK(m);
    error = rename_locked(NODE(b), s, NODE(to->v_fbhv), dest);
    UNLOCK(m);
    return error;
}

static int
data_io(bhv_desc_t *b, uio_t *u, int flags, cred_t *cr, int write)
{
    struct volume *m = NODE(b)->vol;
    struct inode ip;
    int error;
    if (ISDIR(NODE(b)->ino)) return EISDIR;
    LOCK(m);
    error = permitted(m, write ? VWRITE : VREAD, cr);
    if (!error) error = load(m, NODE(b)->ino, &ip);
    if (!error) error = write ? fat_write_file(&ip, u, flags) : fat_read_file(&ip, u);
    UNLOCK(m);
    return error;
}

static int read_data(bhv_desc_t *b, uio_t *u, int f, cred_t *cr, struct flid *fl)
{ return data_io(b, u, f, cr, 0); }
static int write_data(bhv_desc_t *b, uio_t *u, int f, cred_t *cr, struct flid *fl)
{ return data_io(b, u, f, cr, 1); }

struct listing {
    struct volume *vol;
    uio_t *u;
    unsigned pos;
    int (*fmt)(void *, ino_t, off_t, char *);
    int first;
};

static int
emit(struct listing *l, ino_t ino, char *name)
{
    unsigned bytes;
    int error;
    if (l->pos++ < l->u->uio_offset) return 0;
    bytes = l->fmt(l->vol->dirbuf, ino, l->pos, name);
    if (bytes > l->u->uio_resid) return l->first ? EINVAL : FAT_SCAN_FOUND;
    error = uiomove(l->vol->dirbuf, bytes, UIO_READ, l->u);
    if (!error) l->u->uio_offset = l->pos;
    l->first = 0;
    return error;
}

static int
list_entry(struct fat_mount *f, const unsigned char *e, unsigned sector, unsigned slot,
           const char *name, unsigned len, void *arg)
{
    ino_t ino;
    int error;
    if (!strcmp(name, ".") || !strcmp(name, "..")) return 0;
    error = entry_ino(f, e, sector, slot, &ino);
    return error ? error : emit(arg, ino, (char *)name);
}

static int
read_dir(bhv_desc_t *b, uio_t *u, cred_t *cr, int *eof)
{
    struct listing l;
    struct volume *m = NODE(b)->vol;
    ino_t parent;
    int error;
    if (u->uio_offset < 0) return EINVAL;
    l.vol = m;
    l.u = u;
    l.pos = 0;
    l.first = 1;
    l.fmt = GETDENTS_ABI(get_current_abi(),u) == ABI_IRIX5 ? irix5_fs_fmtdirent : fs_fmtdirent;
    LOCK(m);
    error = fat_parent_ino(&m->fat, NODE(b)->ino, &parent);
    if (!error) error = emit(&l, NODE(b)->ino, ".");
    if (!error) error = emit(&l, parent, "..");
    if (!error) error = fat_scan_directory(&m->fat, NODE(b)->ino, list_entry, &l);
    if (eof) *eof = !error;
    UNLOCK(m);
    return error == FAT_SCAN_FOUND ? 0 : error;
}

static unsigned
info_word(const unsigned char *p)
{
    return fat_get_le16(p) | (fat_get_le16(p + 2) << 16);
}

/* Same three signatures as ReBSD fsck.fat, including the full trailer. */
static int
info_valid(const unsigned char *data)
{
    return info_word(data) == 0x41615252u &&
           info_word(data + 484) == 0x61417272u &&
           info_word(data + 508) == 0xaa550000u;
}

static int
read_info(struct fat_mount *f, unsigned sector, unsigned *count, unsigned *hint)
{
    buf_t *bp;
    unsigned char *data;
    int valid;
    if (fat_sector_get(f, sector, &bp, &data)) return 0;
    valid = info_valid(data);
    if (valid) {
        *count = info_word(data + 488);
        if (hint) *hint = info_word(data + 492);
    }
    brelse(bp);
    return valid;
}

/* FAT[1] bits 27 and 26 indicate a clean shutdown and no hard I/O error.
 * FAT32 reserves at least one data cluster for the root directory. */
static int
load_info(struct fat_mount *f)
{
    struct fat_volume *fv = &f->fm_volume;
    unsigned count, hint, other, flags;
    buf_t *bp;
    unsigned char *data;
    if (!f->fm_info || !read_info(f, f->fm_info, &count, &hint) ||
        count >= fv->fv_cluster_count ||
        (hint != FSI_UNKNOWN && !fat_cluster_valid(fv, hint))) return 0;
    if (f->fm_backup && (!read_info(f, f->fm_backup, &other, NULL) ||
                         other != count)) return 0;
    if (fat_sector_get(f, fv->fv_fat_start, &bp, &data)) return 0;
    flags = fat_fat_decode(fv, data + 4);
    brelse(bp);
    if ((flags & 0x0c000000u) != 0x0c000000u) return 0;
    f->fm_free_clusters = count;
    /* The hint can name an allocated cluster. ReBSD checks the FAT first. */
    f->fm_next_free = hint == FSI_UNKNOWN ? 2u : hint;
    return 1;
}

static int
write_info(struct fat_mount *f, unsigned sector, unsigned count)
{
    unsigned i, hint = f->fm_next_free;
    buf_t *bp;
    unsigned char *data;
    int error = fat_sector_get(f, sector, &bp, &data);
    if (error) return error;
    if (!info_valid(data)) {
        brelse(bp);
        return 0;
    }
    if (!fat_cluster_valid(&f->fm_volume, hint)) hint = FSI_UNKNOWN;
    for (i = 0; i < 4; i++) {
        data[488+i] = count >> (8*i);
        data[492+i] = hint >> (8*i);
    }
    return fat_buffer_write(f, bp);
}

static int
sync_volume(struct volume *m)
{
    struct fat_mount *f = &m->fat;
    int error = 0;
    LOCK(m);
    if (f->fm_info && f->fm_info_dirty && !f->fm_read_only) {
        /* Publish the primary last, even when allocations and frees cancel. */
        if (f->fm_backup) error = write_info(f, f->fm_backup, f->fm_free_clusters);
        if (!error) error = write_info(f, f->fm_info, f->fm_free_clusters);
        if (!error) f->fm_info_dirty = 0;
    }
    UNLOCK(m);
    return error;
}

static int sync_fs(bhv_desc_t *b, int flags, cred_t *cr)
{ return sync_volume(BHV_PDATA(b)); }
static int sync_node(bhv_desc_t *b, int flags, cred_t *cr, off_t lo, off_t hi)
{ return sync_volume(NODE(b)->vol); }
static int seek_node(bhv_desc_t *b, off_t old, off_t *pos)
{ return *pos < 0 ? EINVAL : 0; }
static int same_node(bhv_desc_t *a, vnode_t *b)
{ return BHV_TO_VNODE(a)->v_vfsp == b->v_vfsp && NODE(a)->ino == NODE(b->v_fbhv)->ino; }

static int
mount_fs(vfs_t *fs, vnode_t *v, struct mounta *u, char *attr, cred_t *cr)
{
    struct volume *m;
    struct ipfat_args args;
    struct fat_volume *fv;
    buf_t *bp;
    vnode_t *vp, *openvp;
    daddr_t sectors;
    dev_t dev;
    int cached;
    unsigned char *boot;
    int error, unused, mode = fs->vfs_flag & VFS_RDONLY ? FREAD : FREAD|FWRITE;
    if (!_CAP_CRABLE(cr, CAP_MOUNT_MGT)) return EPERM;
    bzero(&args, sizeof args);
    if (u->datalen) {
        if (u->datalen != sizeof args) return EINVAL;
        if (copyin(u->dataptr, &args, sizeof args)) return EFAULT;
        if (args.uid > MAXUID || args.gid > MAXUID || args.mask > 0777)
            return EINVAL;
    }
    if (v->v_type != VDIR) return ENOTDIR;
    if (v->v_count != 1 || (v->v_flag & VROOT)) return EBUSY;
    error = lookupname(u->spec, UIO_USERSPACE, FOLLOW, NULLVPP, &vp, NULL);
    if (error) return error;
    if (vp->v_type != VBLK) { VN_RELE(vp); return ENOTBLK; }
    dev = vp->v_rdev;
    VN_RELE(vp);
    if (vfs_devsearch(dev, VFS_FSTYPE_ANY)) return EBUSY;
    vp = openvp = make_specvp(dev, VBLK);
    VOP_OPEN(openvp, &vp, mode, cr, error);
    if (error) { VN_RELE(vp); return error; }
    m = kmem_zalloc(sizeof(*m), KM_SLEEP);
    m->args = args;
    m->device = vp;
    m->fat.fm_lfn = &m->scan;
    m->fat.fm_dev = dev;
    m->fat.fm_read_only = !(mode & FWRITE);
    fv = &m->fat.fm_volume;
    sectors = spec_devsize(vp);
    if (sectors <= 0 || sectors > 0xffffffffu) { error = ENXIO; goto bad; }
    m->fat.fm_media_sectors = sectors;
    bp = bread(dev, 0, 1);
    boot = (unsigned char *)bp->b_un.b_addr;
    if (geterror(bp) || bp->b_resid) error = EIO;
    else if (fat_volume_parse(fv, boot, sectors) || fv->fv_total_sectors > FAT_MAX_FILE_SECTORS ||
             fv->fv_declared_sectors > sectors) error = EINVAL;
    else if (fv->fv_type == FAT_TYPE_32) {
        unsigned info = fat_get_le16(boot + 48);
        unsigned backup = fat_get_le16(boot + 50);
        if (info && info < fv->fv_reserved_sectors && info != backup) {
            m->fat.fm_info = info;
            if (backup && backup + info < fv->fv_reserved_sectors)
                m->fat.fm_backup = backup + info;
        }
    }
    brelse(bp);
    if (error) goto bad;
    cached = load_info(&m->fat);
    if (!cached) {
        error = fat_count_free_clusters(&m->fat);
        if (error) goto bad;
    }
    mutex_init(&m->lock, MUTEX_DEFAULT, "ipfat");
    spec_mounted(vp);
    vfs_insertbhv(fs, &m->bhv, &ipfat_vfsops, m);
    fs->vfs_fstype = fstype;
    fs->vfs_dev = dev;
    fs->vfs_fsid.val[0] = dev;
    fs->vfs_fsid.val[1] = fstype;
    fs->vfs_bsize = fv->fv_sectors_per_cluster * FAT_SECTOR_SIZE;
    m->root = new_node(m, fs, ROOTINO);
    VN_FLAGSET(m->root, VROOT);
    printf("ipfat: FAT%u sectors=%u cluster=%u %s free=%u (%s)\n",
           fv->fv_type, fv->fv_total_sectors, fs->vfs_bsize,
           m->fat.fm_read_only ? "ro" : "rw", m->fat.fm_free_clusters,
           cached ? "FSInfo" : "scan");
    return 0;
bad:
    kmem_free(m, sizeof(*m));
    VOP_CLOSE(vp, mode, L_TRUE, cr, unused);
    VN_RELE(vp);
    return error;
}

static int
unmount_fs(bhv_desc_t *b, int flags, cred_t *cr)
{
    struct volume *m = BHV_PDATA(b);
    vfs_t *fs = m->root->v_vfsp;
    vnode_t *dev = m->device;
    int error, mode = m->fat.fm_read_only ? FREAD : FREAD|FWRITE;
    if (!_CAP_CRABLE(cr, CAP_MOUNT_MGT)) return EPERM;
    if (m->root->v_count != 1 || m->nodes->next) return EBUSY;
    error = sync_volume(m);
    if (error) return error;
    VN_RELE(m->root);
    spec_unmounted(dev);
    VFS_REMOVEBHV(fs, b);
    mutex_destroy(&m->lock);
    kmem_free(m, sizeof(*m));
    VOP_CLOSE(dev, mode, L_TRUE, cr, error);
    VN_RELE(dev);
    return 0;
}

static int fsroot(bhv_desc_t *b, vnode_t **out)
{
    struct volume *m = BHV_PDATA(b);
    VN_HOLD(m->root);
    *out = m->root;
    return 0;
}

static int fsstats(bhv_desc_t *b, struct statvfs *s, vnode_t *v)
{
    struct volume *m = BHV_PDATA(b);
    vfs_t *fs = m->root->v_vfsp;
    LOCK(m);
    bzero(s, sizeof(*s));
    s->f_bsize = s->f_frsize = fs->vfs_bsize;
    s->f_blocks = m->fat.fm_volume.fv_cluster_count;
    s->f_bfree = s->f_bavail = m->fat.fm_free_clusters;
    s->f_fsid = fs->vfs_dev;
    s->f_flag = vf_to_stf(fs->vfs_flag);
    s->f_namemax = MAXNAMLEN;
    strcpy(s->f_basetype, "fat");
    UNLOCK(m);
    return 0;
}

vfsops_t ipfat_vfsops = {
    BHV_IDENTITY_INIT_POSITION(VFS_POSITION_BASE),
    mount_fs, fs_nosys, fs_nosys, fs_dounmount, unmount_fs, fsroot, fsstats,
    sync_fs, fs_nosys, fs_nosys, fs_realvfsops, fs_import, fs_quotactl
};

int ipfat_init(struct vfssw *sw, int type)
{
    fstype = type;
    ipfat_vnodeops = fdfsvnodeops;
    ipfat_vnodeops.vop_open = open_node;
    ipfat_vnodeops.vop_close = (vop_close_t)fs_noerr;
    ipfat_vnodeops.vop_access = access_node;
    ipfat_vnodeops.vop_read = read_data;
    ipfat_vnodeops.vop_write = write_data;
    ipfat_vnodeops.vop_getattr = get_attr;
    ipfat_vnodeops.vop_setattr = set_attr;
    ipfat_vnodeops.vop_lookup = lookup;
    ipfat_vnodeops.vop_create = create;
    ipfat_vnodeops.vop_mkdir = make_dir;
    ipfat_vnodeops.vop_remove = remove_file;
    ipfat_vnodeops.vop_rmdir = remove_dir;
    ipfat_vnodeops.vop_rename = move_node;
    ipfat_vnodeops.vop_readdir = read_dir;
    ipfat_vnodeops.vop_inactive = inactive;
    ipfat_vnodeops.vop_seek = seek_node;
    ipfat_vnodeops.vop_cmp = same_node;
    ipfat_vnodeops.vop_fsync = sync_node;
    ipfat_vnodeops.vop_attr_get = (vop_attr_get_t)fs_nosys;
    return 0;
}

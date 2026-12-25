/* The IRIX vnode layer uses ROMFS catalog slots as stable file IDs.
 * Slot zero represents the root. Hardware service entries 0..2 are hidden. */
#ifndef IP64_CARTSTORE_H
#define IP64_CARTSTORE_H
#define CF_SECTOR 4096
#define CF_NAMES 54
#define CF_MAX 128
#define CF_ROOT 0
struct cf_entry {
    unsigned parent, size;
    int dir, locked;
    char name[CF_NAMES];
};
enum cf_error {
    CF_OK, CF_MISSING, CF_NOSPACE, CF_EXISTS, CF_LONG, CF_BUSY, CF_RO,
    CF_BADDIR, CF_NOTEMPTY, CF_INVALID, CF_IO, CF_ISDIR
};
extern unsigned cf_bytes(void), cf_free(void), cf_count(void);
extern int cf_start(void *), cf_stat(unsigned, struct cf_entry *);
extern int cf_find(unsigned, const char *, unsigned *);
extern int cf_create(unsigned, const char *, int, unsigned *);
extern int cf_delete(unsigned), cf_rename(unsigned, unsigned, const char *);
extern void cf_begin_write(void);
extern int cf_end_write(void);
extern int cf_transfer(unsigned, unsigned, void *, unsigned *, int);
extern int cf_truncate(unsigned, unsigned);
extern int cf_sync(void);
extern int cf_root_writable(void);
extern int cf_root_write(unsigned, const unsigned char *, unsigned, unsigned char *);
#endif

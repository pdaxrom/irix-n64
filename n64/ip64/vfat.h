/* VFAT directory updates for the IRIX port. The caller holds the mount
 * mutex. Record absolute slot numbers since a name can cross fragmented
 * cluster boundaries. Publish the short entry last. */

static int
utf16_name(const unsigned char *s, unsigned short *out, unsigned *count)
{
    unsigned n = 0, c, more, min;
    if (!*s) return EINVAL;
    while (*s) {
        c = *s++;
        if (c < 0x80) {
            if (c < 32 || strchr("\"*/:<>?\\|", c)) return EINVAL;
            more = min = 0;
        } else if (c >= 0xc2 && c < 0xe0) { more = 1; min = 128; c &= 31; }
        else if (c >= 0xe0 && c < 0xf0) { more = 2; min = 2048; c &= 15; }
        else if (c >= 0xf0 && c < 0xf5) { more = 3; min = 65536; c &= 7; }
        else return EINVAL;
        while (more--) {
            if ((*s & 0xc0) != 0x80) return EINVAL;
            c = (c << 6) | (*s++ & 63);
        }
        if (c < min || c > 0x10ffff || c == 0xffff ||
            (c >= 0xd800 && c <= 0xdfff)) return EINVAL;
        if (n + (c > 65535 ? 2 : 1) > MAXNAMLEN) return ENAMETOOLONG;
        if (c > 65535) {
            c -= 65536;
            out[n++] = 0xd800 | (c >> 10);
            c = 0xdc00 | (c & 1023);
        }
        out[n++] = c;
    }
    if (out[n-1] == ' ' || out[n-1] == '.') return EINVAL;
    *count = n;
    return 0;
}

static unsigned
alias_part(const char *s, const char *end, char *out, unsigned limit)
{
    unsigned n = 0, c;
    while (s < end && n < limit) {
        c = (unsigned char)*s++;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out[n++] = c;
    }
    return n;
}

static int
make_alias(struct node *n, char *name, unsigned char *alias)
{
    struct match hit;
    char text[13], prefix[8], ext[3], tail[9];
    char *end = name, *dot = NULL;
    unsigned i, base, len, x = 0, t;
    int error;
    for (; *end; ++end) if (*end == '.') dot = end;
    if (dot) x = alias_part(dot+1, end, ext, 3);
    base = alias_part(name, dot ? dot : end, prefix, 6);
    if (!base) prefix[base++] = '_';
    for (i = 1; i < 1000000; ++i) {
        sprintf(tail, "~%u", i);
        t = strlen(tail);
        len = MIN(base, 8-t);
        bcopy(prefix, text, len);
        bcopy(tail, text+len, t);
        len += t;
        if (x) {
            text[len++] = '.';
            bcopy(ext, text+len, x);
            len += x;
        }
        text[len] = 0;
        error = find(n, text, &hit);
        if (error == ENOENT)
            return fat_short_name_encode(text, len, alias) ? EINVAL : 0;
        if (error) return error;
    }
    return ENOSPC;
}

static int
put_slot(struct volume *m, unsigned where, unsigned char *record)
{
    buf_t *bp;
    unsigned char *data;
    int error = fat_sector_get(&m->fat, where/16, &bp, &data);
    if (error) return error;
    data += (where % 16) * FAT_DIRENT_SIZE;
    if (record) bcopy(record, data, FAT_DIRENT_SIZE);
    else data[0] = FAT_DIRENT_DELETED;
    return fat_buffer_write(&m->fat, bp);
}

static int
erase_long(struct volume *m, struct match *a)
{
    int error;
    while (a->nlong) {
        error = put_slot(m, a->slots[--a->nlong], NULL);
        if (error) return error;
    }
    return 0;
}

/* Locate adjacent free slots in directory order. The FAT16 root has a
 * fixed size. For a cluster chain extend it only when the last cluster
 * has no room. Keep a zero end marker when replacing the previous one. */
static int
reserve_slots(struct node *n, unsigned need, unsigned *where)
{
    struct fat_mount *f = &n->vol->fat;
    struct fat_volume *v = &f->fm_volume;
    int fixed = n->ino == ROOTINO && v->fv_type == FAT_TYPE_16;
    unsigned c = n->ino == ROOTINO ? v->fv_root_cluster : n->ino & FAT_DIR_CLUSTER_MASK;
    unsigned sectors = fixed ? v->fv_root_dir_sectors : v->fv_sectors_per_cluster;
    unsigned first, next, runs = 0, visited = 0, i, j;
    unsigned char *data, zero[32];
    buf_t *bp;
    int error, end = 0;
    for (;;) {
        if (++visited > v->fv_cluster_count || (!fixed && !fat_cluster_valid(v,c))) return EIO;
        first = fixed ? v->fv_root_dir_start : fat_cluster_first_sector(v,c);
        for (i = first; i < first + sectors; i++) {
            error = fat_sector_get(f, i, &bp, &data);
            if (error) return error;
            for (j = 0; j < 16; j++, data += 32) {
                if (runs == need) {
                    brelse(bp);
                    bzero(zero, sizeof zero);
                    return put_slot(n->vol, i*16+j, zero);
                }
                if (*data == FAT_DIRENT_END) end = 1;
                if (end || *data == FAT_DIRENT_DELETED) where[runs++] = i*16+j;
                else runs = 0;
                if (runs == need && !end) { brelse(bp); return 0; }
            }
            brelse(bp);
        }
        if (fixed) return runs == need ? 0 : ENOSPC;
        error = fat_next_cluster(f, c, &next);
        if (error) return error;
        if (!next) {
            if (runs == need) return 0;
            error = fat_cluster_alloc(f, 1, &next);
            if (error) return error;
            error = fat_cluster_write(f, c, next);
            if (error) { (void)fat_cluster_release(f, next); return error; }
        }
        c = next;
    }
}

static int
insert_name(struct node *n, char *name, int dir, unsigned cluster,
            unsigned char *source, int keep_alias, struct match *a)
{
    static const unsigned offsets[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
    struct volume *m = n->vol;
    unsigned length, count, ord, i, at, value, where[21];
    unsigned char alias[11], record[32];
    char decoded[13];
    int error;
    a->nlong = 0;
    error = utf16_name((unsigned char *)name, m->utf16, &length);
    if (error) return error;
    if (keep_alias) bcopy(source, alias, sizeof alias);
    else if (fat_short_name_encode(name, strlen(name), alias)) {
        error = make_alias(n, name, alias);
        if (error) return error;
    }
    if (source) {
        bcopy(source, a->entry, 32);
        bcopy(alias, a->entry, 11);
        a->entry[12] = 0;
    } else fat_dirent_encode(a->entry, alias, dir ? FAT_ATTR_DIRECTORY : FAT_ATTR_ARCHIVE,
                             cluster, 0);
    if (fat_short_name(a->entry, decoded, sizeof decoded) < 0) return EINVAL;
    count = strcmp(decoded, name) ? (length + 12)/13 : 0;
    if (!count && !source)
        return fat_entry_insert(&m->fat, n->ino, alias, a->entry[11], cluster,
                                &a->sector, &a->slot);
    error = reserve_slots(n, count + 1, where);
    if (error) return error;
    a->sector = where[count] / 16;
    a->slot = where[count] % 16;
    for (ord = count; ord; --ord) {
        bzero(record, sizeof record);
        record[0] = ord | (ord == count ? 0x40 : 0);
        record[11] = FAT_ATTR_LONG_NAME;
        record[13] = fat_lfn_checksum(alias);
        for (i = 0; i < 13; ++i) {
            at = (ord-1)*13 + i;
            value = at < length ? m->utf16[at] : at == length ? 0 : 0xffff;
            record[offsets[i]] = value;
            record[offsets[i]+1] = value >> 8;
        }
        error = put_slot(m, where[count-ord], record);
        if (error) break;
        a->slots[a->nlong++] = where[count-ord];
    }
    if (!error) error = put_slot(m, where[count], a->entry);
    if (error) erase_long(m, a);
    return error;
}

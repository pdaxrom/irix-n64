/* Interface to SGI efscopy's extent allocator and data mover. */
#include "libefs.h"
extern EFS_MOUNT *tomp[];
extern extent *mkboth(EFS_MOUNT *, struct efs_dinode *, struct efs_dinode *,
                      int, efs_ino_t);
extern void excopy(EFS_MOUNT *, extent *, extent *, int);
extern void copy_error(const char *);

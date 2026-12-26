#ifndef IP64_MEDIA_H
#define IP64_MEDIA_H
#include <sys/types.h>
#include <sys/ioctl.h>
#include "diskio.h"

enum media_kind { WHOLE_DISK, PARTITION, CHECK_EFS };
int disk_open(const char *, int, enum media_kind);
#endif

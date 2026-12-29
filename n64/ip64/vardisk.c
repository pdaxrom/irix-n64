#define VAR_BOARD "IP64"
#include <sys/types.h>
#include <sys/invent.h>
#include "ip64invent.h"
#define VAR_KB IP64_VAR_KB
#define VAR_COMPRESS IP64_VAR_COMPRESS
#define VAR_SWAP_KB IP64_ZRAM_KB
#define VAR_INVENTORY() device_inventory_add(ip64_vardev, INV_DISK, INV_IP64_VAR, 0, 0, VAR_KB)
#include "../common/vardisk.h"

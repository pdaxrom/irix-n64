/* Included by the private IP63 copy of os/main.c. */
#include <sys/errno.h>
#include <sys/IP63.h>
#include "../../n64/common/rootcheck.h"

volatile unsigned ip63_mount_state, ip63_mount_free, ip63_init_pid;
extern void ip63_root_report(unsigned, unsigned);
extern void ip63_mount_var(void);
extern void ip63_sd_init(void);
static void ip63_progress(unsigned state)
{
    ip63_mount_state = state;
    ip63_mount_free = GLOBAL_FREEMEM_SNAP();
    ip63_root_report(state, ip63_mount_free);
}
static void ip63_before_root(void)
{
    check_root_device();
    ip63_sd_init();
    ip63_progress(0);
}
static void ip63_after_root(void)
{
    check_root_mount();
    ip63_progress(2);
}
static void ip63_after_hwgfs(void)
{
    ip63_progress(3);
    ip63_mount_var();
}

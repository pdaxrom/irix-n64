/* IP64 hooks for SGI Proclaim. Keep the SGI lease cache, daemon and timers.
 * Only /var is writable on the single-user image. */
#include <unistd.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <sys/times.h>

#define IP64_NTPDATE "/usr/etc/ntpdate"
static int ip64_ntp_pending;
static struct in_addr ip64_ntp;

static int ip64;
static struct in_addr ip64_router, ip64_dns[3];
static unsigned ip64_servers;
static u_long ip64_mask, ip64_gateway;

/* The interface name also becomes the suffix of both lease files. */
static char *
ip64_ifname(char *name)
{
    if (!*name || *name == '-' || strchr(name, '/') || strlen(name) >= IFNAMSIZ) {
        fprintf(stderr, "proclaim: invalid interface name\n");
        exit(1);
    }
    return name;
}

/* IRIX ether_start sets IFF_RUNNING only once an in_ifaddr exists. */
static int
ip64_start(void)
{
    struct ifreq req;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    int result;
    if (fd < 0) return -1;
    memset(&req, 0, sizeof(req));
    strcpy(req.ifr_name, InterfaceName);
    result = ioctl(fd, SIOCGIFADDR, &req);
    if (result < 0 && errno == EADDRNOTAVAIL) {
        memset(&req.ifr_addr, 0, sizeof(req.ifr_addr));
        req.ifr_addr.sa_family = AF_INET;
        result = ioctl(fd, SIOCSIFADDR, &req);
    }
    close(fd);
    return result;
}

/* Keep the numeric options used by the SGI state machine. Bound both the
 * input and the END tag by the actual UDP payload, including short replies. */
static int
ip64_options(struct bootp *bp, unsigned size)
{
    u_char *p = bp->dh_opts, *out = p, *end;
    unsigned tag, len;
    if (size > DHCP_OPTS_SIZE) return 1;
    end = p + size;
    ip64_router.s_addr = ip64_servers = ip64_ntp.s_addr = 0;
    bp->bp_sname[sizeof(bp->bp_sname) - 1] = 0;
    while (p < end) {
        tag = *p++;
        if (tag == END_TAG) {
            *out = END_TAG;
            return 0;
        }
        if (tag == PAD_TAG) continue;
        if (p == end) return 1;
        len = *p++;
        if (len > end - p) return 1;
        if (tag == NTP_SERVERS_TAG) {
            /* Option 42 is an ordered list of IPv4 addresses. A bad
             * optional time server must not invalidate a usable lease. */
            if (len && !(len % 4)) memcpy(&ip64_ntp, p, 4);
            p += len;
            continue;
        }
        if (tag == ROUTER_TAG || tag == DNSSERVERS_TAG) {
            if (!len || len % 4) return 1;
            if (tag == ROUTER_TAG) memcpy(&ip64_router, p, 4);
            else {
                ip64_servers = len / 4 > 3 ? 3 : len / 4;
                memcpy(ip64_dns, p, 4 * ip64_servers);
            }
        } else if (tag == DHCP_MSG_TAG || tag == DHCP_SERVER_TAG ||
                   tag == RENEW_LEASE_TIME_TAG || tag == REBIND_LEASE_TIME_TAG ||
                   tag == SUBNETMASK_TAG || tag == IP_LEASE_TIME_TAG) {
            if (len != (tag == DHCP_MSG_TAG ? 1 : 4)) return 1;
        } else {
            p += len;
            continue;
        }
        *out++ = tag;
        *out++ = len;
        memmove(out, p, len);
        out += len;
        p += len;
    }
    return 1;
}

/* Run only on a change of address, netmask or router. No DHCP strings are
 * evaluated by the shell. Preserve the lease if only DNS changed. */
static int
ip64_configure(u_long addr, u_long mask, u_long router)
{
    char address[16], gateway[16], netmask[16];
    struct in_addr a;
    int status;
    pid_t pid, child;
    if (addr == InterfaceAddr && mask == ip64_mask && router == ip64_gateway)
        return 0;
    a.s_addr = addr;
    strcpy(address, inet_ntoa(a));
    a.s_addr = mask;
    strcpy(netmask, inet_ntoa(a));
    a.s_addr = router;
    strcpy(gateway, inet_ntoa(a));
    pid = fork();
    if (pid < 0) return -1;
    if (!pid) {
        execl("/sbin/sh", "sh", "/etc/netstart", address, gateway, netmask,
              ip64_gateway ? "replace" : "add", InterfaceName, (char *)0);
        _exit(1);
    }
    do child = waitpid(pid, &status, 0); while (child < 0 && errno == EINTR);
    if (child != pid || status) return -1;
    InterfaceAddr = addr;
    ip64_mask = mask;
    ip64_gateway = router;
    return 0;
}

static int
ip64_apply(u_long addr, u_long mask, u_int lease)
{
    unsigned i;
    FILE *file;
    struct in_addr a;
    char address[16], netmask[16], gateway[16];
    /* A renewal can omit options that have not changed. */
    if (!mask) mask = ip64_mask;
    if (!ip64_router.s_addr) ip64_router.s_addr = ip64_gateway;
    if (!addr || !mask || !lease || ((ip64_router.s_addr ^ addr) & mask
        && ip64_router.s_addr)) return -1;
    a.s_addr = addr;
    strcpy(address, inet_ntoa(a));
    a.s_addr = mask;
    strcpy(netmask, inet_ntoa(a));
    strcpy(gateway, inet_ntoa(ip64_router));
    printf("DHCPACK %s mask %s router %s DNS %s lease %u seconds\n",
           address, netmask, gateway, ip64_servers ? inet_ntoa(ip64_dns[0]) : "-", lease);
    fflush(stdout);
    if (ip64_configure(addr, mask, ip64_router.s_addr)) return -1;
    if (!ip64_servers) return 0;
    file = fopen("/var/resolv.tmp", "w");
    if (!file) return -1;
    for (i = 0; i < ip64_servers; i++)
        fprintf(file, "nameserver %s\n", inet_ntoa(ip64_dns[i]));
    fprintf(file, "hostresorder local bind\n");
    i = ferror(file);
    if (fclose(file) || i || rename("/var/resolv.tmp", "/var/resolv.conf")) {
        unlink("/var/resolv.tmp");
        return -1;
    }
    return 0;
}

/* All attempts share the same deadline, including resolver time. */
static int
ip64_ntpdate(const char *server, clock_t ticks, unsigned budget)
{
    struct tms usage;
    int status;
    pid_t pid, child;

    pid = fork();
    if (pid < 0) {
        syslog(LOG_ERR, "ntpdate fork: %m");
        return -1;
    }
    if (!pid) {
        execl(IP64_NTPDATE, "ntpdate", "-b", "-u", "-s", "-p", "3",
              "-t", "2", server, (char *)0);
        _exit(127);
    }
    for (;;) {
        child = waitpid(pid, &status, WNOHANG);
        if (child == pid || (child < 0 && errno != EINTR)) break;
        if ((unsigned)times(&usage) - (unsigned)ticks >= budget) {
            kill(pid, SIGKILL);
            do child = waitpid(pid, &status, 0); while (child < 0 && errno == EINTR);
            syslog(LOG_WARNING, "ntpdate timed out");
            return -1;
        }
        sleep(1);
    }
    if (child != pid || !WIFEXITED(status) || WEXITSTATUS(status) == 127) {
        syslog(LOG_ERR, "cannot run ntpdate");
        return -1;
    }
    return WEXITSTATUS(status);
}

/* Run once after the address, route and resolver are in place, including
 * when the first ACK arrives after Proclaim has gone into the background.
 * A failed time sync is not a DHCP error. */
static void
ip64_sync_clock(time_t *start, unsigned lease, unsigned t1)
{
    struct tms usage;
    clock_t ticks;
    long hz;
    time_t before;
    unsigned elapsed, limit, age, budget;

    if (!ip64_ntp_pending || (!ip64_ntp.s_addr && !ip64_servers)) return;
    hz = sysconf(_SC_CLK_TCK);
    ticks = times(&usage);
    before = time(0);
    if (hz <= 0 || ticks == (clock_t)-1 || before == (time_t)-1) return;
    /* Configuring the interface already consumed part of the first lease. */
    if (!t1 || t1 >= lease) t1 = lease / 2;
    age = before - *start;
    if (age >= t1) return;
    limit = t1 - age;
    if (limit > 12) limit = 12;
    budget = limit * hz;
    ip64_ntp_pending = 0;
    if (ip64_ntp.s_addr)
        ip64_ntpdate(inet_ntoa(ip64_ntp), ticks, budget);
    else {
        const char *name = getenv("NTP_SERVER");
        const char *backup = getenv("NTP_BACKUP");
        if (name && *name && ip64_ntpdate(name, ticks, budget) == 1 &&
            backup && *backup && (unsigned)times(&usage) - (unsigned)ticks < budget)
            ip64_ntpdate(backup, ticks, budget);
    }

    /* Proclaim stores absolute lease times. Only charge the time actually
     * spent waiting, even if the clock just stepped forward by decades. */
    elapsed = ((unsigned)times(&usage) - (unsigned)ticks) / hz;
    *start += time(0) - before - (time_t)elapsed;
}

static void
ip64_expire(void)
{
    char path[256];
    unlink("/var/resolv.conf");
    sprintf(path, "%s/%s.%s", clientInfoDir, CLIENT_CACHE, InterfaceName);
    unlink(path);
    sprintf(path, "%s/%s.%s", clientInfoDir, CLIENT_CACHE_ASCII, InterfaceName);
    unlink(path);
    if (ip64_configure(0, 0, 0)) exit(1);
}

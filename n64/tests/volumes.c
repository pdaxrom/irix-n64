/* Installed only on the disposable USB test EFS. All paths refer to the
 * four partitions made by n64/ares/mbr.c. Never run on physical media. */
#include <sys/types.h>
#include <sys/capability.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/mount.h>
#include <sys/swap.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include "../ip64/fatmount.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d ",__LINE__); perror(#x); exit(1); } } while (0)

#define DEV "/hw/disk/usb0p"
#define RAW "/hw/rdisk/usb0p"
static unsigned char data[4213], copy[sizeof data];

static void
attach(char *dev, char *dir, char *type, int ro)
{
    cap_value_t cap = CAP_MOUNT_MGT;
    cap_t saved = cap_acquire(1, &cap);
    struct statvfs st;
    CHECK(!mount(dev, dir, MS_DATA | (ro ? MS_RDONLY : 0), type, (void *)0, 0));
    cap_surrender(saved);
    CHECK(!statvfs(dir, &st) && !strcmp(st.f_basetype, type));
    CHECK(!!(st.f_flag & ST_RDONLY) == ro);
    printf("mounted %s on %s %s\n",dev,dir,ro ? "ro" : "rw");
}

static void
detach(void)
{
    cap_value_t cap = CAP_MOUNT_MGT;
    cap_t saved = cap_acquire(1, &cap);
    CHECK(!umount("/fat32"));
    CHECK(!umount("/data"));
    CHECK(!umount("/fat16"));
    cap_surrender(saved);
}

static void
check_file(char *name, unsigned seed, int ro)
{
    int fd;
    unsigned i;
    for (i = 0; i < sizeof data; i++) data[i] = i * 29 + (i >> 8) + seed;
    if (!ro) {
        fd = open(name, O_CREAT | O_WRONLY | O_EXCL, 0644);
        CHECK(fd >= 0);
        CHECK(write(fd, data, 1031) == 1031);
        CHECK(!close(fd));
        fd = open(name, O_WRONLY | O_APPEND);
        CHECK(fd >= 0);
        CHECK(write(fd, data+1031, sizeof data-1031) == sizeof data-1031);
        CHECK(!close(fd));
    } else if (ro > 0) {
        CHECK(open(name, O_WRONLY) == -1 && (errno == EROFS || errno == EACCES));
    }
    fd = open(name, O_RDONLY);
    CHECK(fd >= 0);
    CHECK(read(fd,copy,sizeof copy) == sizeof copy && !memcmp(data,copy,sizeof copy));
    CHECK(read(fd,copy,1) == 0);
    CHECK(!close(fd));
}

static void
names(char *volume, int ro)
{
    char *one = "Console transfer first.txt", *two = "Console transfer second.txt";
    /* Cyrillic and a supplementary character, independent of compiler locale. */
    char *renamed = "Console \320\244\320\273\320\265\321\210\320\272\320\260 \360\237\222\276.txt";
    char *dir = "Long IRIX directory";
    char longest[256];
    DIR *list;
    struct dirent *e;
    int seen = 0, fd;
    memset(longest, 'x', 251);
    strcpy(longest+251, ".bin");
    CHECK(!chdir(volume));
    if (!ro) CHECK(!mkdir(dir,0755));
    CHECK(!chdir(dir));
    if (!ro) {
        check_file(one, 11, 0);
        check_file(two, 12, 0);
        check_file("CONSOL~1.TXT", 11, -1);
        check_file("CONSOL~2.TXT", 12, -1);
        CHECK(!rename(one, renamed));
        CHECK(access(one, F_OK) < 0 && errno == ENOENT);
        CHECK(access("CONSOL~1.TXT", F_OK) < 0 && errno == ENOENT);
        fd = open("Temporary long file.txt", O_CREAT|O_WRONLY, 0644);
        CHECK(fd >= 0 && write(fd,"tmp",3)==3 && !close(fd));
        CHECK(!unlink("Temporary long file.txt"));
        CHECK(!mkdir("Temporary directory",0755));
        CHECK(!rmdir("Temporary directory"));
        CHECK(open("Bad:name", O_CREAT|O_WRONLY, 0644) < 0);
    }
    check_file(longest, 13, ro);
    check_file(renamed, 11, ro ? 1 : -1);
    check_file(two, 12, ro ? 1 : -1);
    check_file("CONSOL~2.TXT", 12, ro ? 1 : -1);
    list = opendir(".");
    CHECK(list != NULL);
    while ((e = readdir(list)) != NULL) {
        if (!strcmp(e->d_name,renamed)) seen |= 1;
        else if (!strcmp(e->d_name,two)) seen |= 2;
        else if (!strcmp(e->d_name,longest)) seen |= 4;
        else CHECK(!strcmp(e->d_name,".") || !strcmp(e->d_name,".."));
    }
    closedir(list);
    CHECK(seen == 7);
    CHECK(!chdir("/"));
    printf("VFAT %s long names OK\n",volume);
}

static void
moves(char *volume, int ro)
{
    char *src = "Transfer folder/Old file.txt";
    char *dst = "New parent/Target file.txt";
    char *moved = "New parent/Moved folder";
    struct stat p, q;
    DIR *dir;
    struct dirent *e;
    int fd, old, other, seen = 0;
    CHECK(!chdir(volume));
    if (!ro) {
        CHECK(!mkdir("Transfer folder", 0755));
        CHECK(!mkdir("New parent", 0755));
        check_file(src, 21, 0);
        check_file(dst, 22, 0);
        fd = open(src, O_RDONLY);
        old = open(dst, O_RDWR);
        other = open(dst, O_RDONLY);
        CHECK(fd >= 0 && old >= 0 && other >= 0);
        CHECK(!rename(src, dst));
        CHECK(access(src, F_OK) < 0 && errno == ENOENT);
        CHECK(read(fd, copy, 1) == 1 && copy[0] == 21);
        CHECK(read(old, copy, 1) == 1 && copy[0] == 22);
        CHECK(lseek(old,0,SEEK_END) == sizeof data && write(old, "!", 1) == 1);
        CHECK(!fstat(other, &p) && !p.st_nlink && p.st_size == sizeof data + 1);
        CHECK(!close(fd) && !close(old) && !close(other));
        check_file(dst, 21, -1);
        CHECK(!rename(dst, "New parent/TARGET file.txt"));
        check_file("New parent/TARGET~1.TXT", 21, -1);
        fd = open("Unlinked.txt", O_CREAT|O_EXCL|O_RDWR, 0600);
        CHECK(fd >= 0 && !unlink("Unlinked.txt"));
        CHECK(write(fd, "!", 1) == 1 && !fstat(fd, &p) && !p.st_nlink);
        CHECK(!close(fd) && access("Unlinked.txt", F_OK) < 0 && errno == ENOENT);
        CHECK(!mkdir("Transfer folder/Child", 0755));
        CHECK(rename("Transfer folder", "Transfer folder/Child/Loop") < 0 && errno == EINVAL);
        CHECK(rename("Transfer folder", "New parent") < 0 && errno == ENOTEMPTY);
        CHECK(rename(dst, "Transfer folder") < 0 && errno == EISDIR);
        CHECK(rename("Transfer folder", dst) < 0 && errno == ENOTDIR);
        CHECK(!mkdir(moved, 0755));
        CHECK(!rename("Transfer folder", moved));
        CHECK(!rename("New parent/Moved folder/Child", "Back at root"));
        CHECK(!rename("Back at root", "New parent/Moved folder/Child again"));
        CHECK(!rename("New parent/Moved folder/Child again", "Back at root"));
        CHECK(!rename("FILE.BIN", "New parent/Moved folder/Copied.bin"));
        CHECK(!rename("New parent/Moved folder/Copied.bin", "FILE.BIN"));
    } else {
        CHECK(rename(dst, "Should fail") < 0 && errno == EROFS);
        CHECK(mkdir("Should fail", 0755) < 0 && errno == EROFS);
    }
    CHECK(!stat("New parent", &p) && !stat("New parent/Moved folder/..", &q));
    CHECK(p.st_ino == q.st_ino);
    CHECK(!stat(".", &p) && !stat("Back at root/..", &q));
    CHECK(p.st_ino == q.st_ino);
    CHECK(access("Transfer folder", F_OK) < 0 && errno == ENOENT);
    dir = opendir("New parent");
    CHECK(dir != NULL);
    while ((e = readdir(dir)) != NULL)
        if (!strcmp(e->d_name, "TARGET file.txt")) ++seen;
    closedir(dir);
    CHECK(seen == 1);
    check_file(dst, 21, ro ? 1 : -1);
    CHECK(!chdir("/"));
    printf("VFAT %s uid=%u moves OK\n", volume, (unsigned)geteuid());
}

static void
drop_privileges(gid_t group)
{
    cap_t caps;
    CHECK(!setgroups(0, NULL));
    CHECK(!setgid(group) && !setuid(100) && geteuid() == 100 && getegid() == group);
    /* setuid alone can leave the single-user shell's DAC privileges effective. */
    caps = cap_init();
    CHECK(caps && !cap_set_proc(caps) && !cap_free(caps));
    caps = cap_get_proc();
    CHECK(caps && !caps->cap_effective && !caps->cap_permitted && !cap_free(caps));
}

static void
as_user(int ro)
{
    int status;
    pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        drop_privileges(100);
        names("/fat32", ro);
        names("/fat16", ro);
        moves("/fat32", ro);
        moves("/fat16", ro);
        if (!ro)
            CHECK(rename("/fat32/FILE.BIN","/fat16/Across") < 0 && errno == EXDEV);
        _exit(0);
    }
    CHECK(wait(&status) == child && status == 0);
}

static void
permissions(void)
{
    cap_value_t cap = CAP_MOUNT_MGT;
    cap_t saved = cap_acquire(1, &cap);
    struct ipfat_args args = {101, 102, 0002};
    struct stat st;
    int status, member, fd;
    pid_t child;
    CHECK(!mount(DEV "4", "/fat16", MS_DATA, "fat", &args, sizeof args));
    cap_surrender(saved);
    CHECK(!stat("/fat16/FILE.BIN", &st) && st.st_uid == args.uid &&
          st.st_gid == args.gid && (st.st_mode & 0777) == 0664);
    for (member = 0; member <= 1; ++member) {
        child = fork();
        CHECK(child >= 0);
        if (!child) {
            drop_privileges(member ? args.gid : 100);
            CHECK(!chdir("/fat16"));
            if (member) {
                fd = open("Test group", O_WRONLY|O_CREAT|O_EXCL, 0600);
                CHECK(fd >= 0 && write(fd,"test",4)==4 && !close(fd));
                CHECK(!rename("Test group", "Group OK") && !unlink("Group OK"));
            } else {
                CHECK(!access("FILE.BIN", R_OK));
                errno = 0;
                fd = open("FILE.BIN", O_WRONLY|O_TRUNC);
                CHECK(fd < 0 && errno == EACCES);
                CHECK(mkdir("Forbidden", 0755) < 0 && errno == EACCES);
                CHECK(rename("FILE.BIN","Forbidden") < 0 && errno == EACCES);
                CHECK(unlink("FILE.BIN") < 0 && errno == EACCES);
            }
            _exit(0);
        }
        CHECK(wait(&status) == child && status == 0);
    }
    saved = cap_acquire(1, &cap);
    CHECK(!umount("/fat16"));
    cap_surrender(saved);
    puts("VFAT group and mask OK");
}

static void
files(int ro)
{
    int fd;
    attach(DEV "1","/fat32","fat",ro);
    attach(DEV "2","/data","efs",ro);
    attach(DEV "4","/fat16","fat",ro);
    fd = open("/data/probe", O_RDONLY);
    CHECK(fd >= 0 && read(fd,copy,5) == 5 && !memcmp(copy,"IP64\n",5));
    close(fd);
    if (!ro) {
        fd = open("/data/irix.txt", O_CREAT|O_EXCL|O_WRONLY, 0644);
        CHECK(fd >= 0 && write(fd,"IP64-USB\n",9) == 9 && !close(fd));
    }
    check_file("/data/file.bin", 25, ro);
    check_file("/fat32/FILE.BIN", 55, ro);
    check_file("/fat16/FILE.BIN", 95, ro);
    as_user(ro);
    sync();
    detach();
}

static void
check_swap(int stress)
{
    cap_value_t cap = CAP_SWAP_MGT;
    cap_t saved = cap_acquire(1, &cap);
    xswapres_t s;
    swapres_t r;
    off_t old, active, after;
    int count = swapctl(SC_GETNSWP);
    memset(&s, 0, sizeof s);
    memset(&r, 0, sizeof r);
    s.sr_name = r.sr_name = DEV "3";
    s.sr_pri = 1;
    s.sr_length = s.sr_maxlength = s.sr_vlength = -1;
    CHECK(count >= 0 && !swapctl(SC_GETSWAPTOT, &old));
    CHECK(!swapctl(SC_SGIADD, &s));
    CHECK(swapctl(SC_GETNSWP) == count+1 && !swapctl(SC_GETSWAPTOT, &active));
    printf("USB swap %ld -> %ld blocks\n",(long)old,(long)active);
    CHECK(active > old && active - old <= 8192);
    if (stress) {
        unsigned i, n = 1280;
        int status;
        pid_t child = fork();
        CHECK(child >= 0);
        if (!child) {
            volatile unsigned *pages = malloc(n * 4096);
            CHECK(pages != NULL);
            for (i = 0; i < n; ++i)
                pages[1024*i] = 0xda700001u * (i+1);
            puts("USB swap working set allocated");
            for (i = n; i; --i)
                CHECK(pages[1024*(i-1)] == 0xda700001u * i);
            _exit(0);
        }
        CHECK(wait(&status) == child && status == 0);
        puts("USB swap contents OK");
    }
    CHECK(!swapctl(SC_REMOVE, &r));
    CHECK(swapctl(SC_GETNSWP) == count && !swapctl(SC_GETSWAPTOT, &after) && after == old);
    cap_surrender(saved);
}

int main(int argc, char **argv)
{
    struct stat old, next;
    int fd, i;
    setbuf(stdout, NULL);
    CHECK(!stat(RAW "4", &old));
    fd = open(RAW "2", O_RDWR);
    CHECK(fd >= 0 && lseek(fd,1048576,SEEK_SET) == 1048576 && read(fd,copy,512) == 0);
    CHECK(write(fd,copy,512) == -1 && errno == ENOSPC);
    close(fd);
    files(0);
    permissions();
    check_swap(argc == 2 && !strcmp(argv[1], "stress"));
    puts("UMASS-REPLUG");
    for (i = 0; i < 6; ++i) {
        sleep(1);
        if (!stat(RAW "4",&next) && next.st_rdev != old.st_rdev) break;
    }
    CHECK(i < 6);
    files(1);
    puts("VOLUMES-PASS");
    return 0;
}

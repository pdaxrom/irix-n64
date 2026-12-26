/* Query installed SGI product records, including makerom's -D 1 dev. */
#include "../product.h"
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int numeric, depth = 3, printed;
static unsigned char *last_image;

static void collect(const Product *p)
{
    char name[384];
    int i, first;
    const Part *parts[3];
    time_t date;
    struct tm *tm;

    if (!(*p->subsystem.flags & INSTALLED)) return;
    if (!(*p->image.flags & *p->product.flags & INSTALLED)) bad_product();
    first = !last_image ? 0 : last_image == p->image.flags ? 2 : 1;
    last_image = p->image.flags;
    date = (time_t)value32(p->date);
    tm = localtime(&date);
    if (!tm) bad_product();
    parts[0] = &p->product;
    parts[1] = &p->image;
    parts[2] = &p->subsystem;
    if (!printed++) {
        printf("I = Installed, R = Removed\n\n   Name                 %s\n",
               numeric ? "Version     Description" : "Date      Description");
    }
    if (!first && depth > 1) putchar('\n');
    name[0] = 0;
    for (i = 0; i < depth; i++) {
        if (i) strcat(name, ".");
        strcat(name, parts[i]->name);
        if (i < first) continue;
        printf("I  %-20s ", name);
        if (numeric) printf("%10lu", p->version);
        else printf("%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday, tm->tm_year % 100);
        printf("  %s\n", parts[i]->description);
    }
}

static int report(const char *file)
{
    unsigned char *buf;
    char path[512];
    struct stat st;
    FILE *fp;

    if (!*file || file[0] == '.' || strchr(file, '/') ||
        strlen(file) + sizeof "/var/inst/" > sizeof path) return 1;
    sprintf(path, "/var/inst/%s", file);
    if (stat(path, &st) || !S_ISREG(st.st_mode) || !(fp = fopen(path, "rb")))
        return 1;
    if (st.st_size <= 0 || st.st_size >= MAX_DESCRIPTOR) bad_product();
    buf = malloc((size_t)st.st_size);
    if (!buf || fread(buf, 1, st.st_size, fp) != st.st_size ||
        getc(fp) != EOF || ferror(fp)) bad_product();
    fclose(fp);
    last_image = NULL;
    parse_product(buf, st.st_size, collect);
    free(buf);
    return !last_image;
}

int main(int argc, char **argv)
{
    int opt, failed = 0;
    while ((opt = getopt(argc, argv, "nD:")) != -1) {
        if (opt == 'n') numeric = 1;
        else if (opt == 'D' && optarg[0] >= '1' && optarg[0] <= '3' && !optarg[1])
            depth = optarg[0] - '0';
        else {
            fprintf(stderr, "usage: showprods [-n] [-D 1|2|3] [product ...]\n");
            return 1;
        }
    }
    if (optind == argc) {
        DIR *dir = opendir("/var/inst");
        struct dirent *de;
        if (!dir) { perror("/var/inst"); return 1; }
        while ((de = readdir(dir)) != NULL)
            if (de->d_name[0] != '.') report(de->d_name);
        closedir(dir);
    } else {
        for (; optind < argc; optind++)
            if (report(argv[optind])) {
                fprintf(stderr, "showprods: %s is not installed\n", argv[optind]);
                failed = 1;
            }
    }
    return failed || !printed || fflush(stdout);
}

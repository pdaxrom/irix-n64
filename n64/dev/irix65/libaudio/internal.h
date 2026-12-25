#include <sys/hdsp.h>

struct _ALconfig {
    int frames, channels, width, format, device, limit;
    double maximum;
};

struct _ALport {
    struct _ALconfig config;
    int fd, slots, bytes;
    volatile rbheader_t *ring;
};

int al_failure(int);
int al_control(int, void *);

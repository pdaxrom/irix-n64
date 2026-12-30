#include "../ip63/hxkern.h"
#include "io.h"

extern int rescue_probe(struct rescue_range *);
extern int rescue_transfer(struct rescue_request *, int);

/* Only one console updater. No user pointer or network-provided LBA ever
 * reaches the SD code. The stock root and raw root remain read-only. */
static struct rescue_request request;
static int busy;

int rescue_ioctl(int cmd, void *arg, int flags, cred_t *cr)
{
    int error = 0;
    int probe = cmd == RES_PROBE;
    if (cr->cr_uid || (cmd == RES_APPLY && !(flags & FWRITE))) return EPERM;
    /* IP63 is uniprocessor. Do not sleep between testing and claiming busy. */
    if (busy) return EBUSY;
    busy = 1;
    if (copyin(arg, &request.range, sizeof(request.range)))
        error = EFAULT;
    else {
        if (!probe) {
            if (!request.range.payload)
                bzero(request.data, RES_BYTES);
            else if (copyin((void *)request.range.payload, request.data, RES_BYTES))
                error = EFAULT;
        }
        if (!error && (probe ? rescue_probe(&request.range) : rescue_transfer(&request, cmd == RES_APPLY)))
            error = EIO;
        if (!error && copyout(&request.range, arg, sizeof(request.range)))
            error = EFAULT;
    }
    busy = 0;
    return error;
}

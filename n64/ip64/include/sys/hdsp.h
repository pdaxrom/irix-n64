/* Shared o32 HDSP playback ABI. Locations are 32-bit words. */
#ifndef IP64_SYS_HDSP_H
#define IP64_SYS_HDSP_H
#include "../dmedia/audio.h"

#define HDSP_FIND_MINOR 2
#define HDSP_ACQUIRE_AUDIO_RB 3
#define HDSP_SET_RB_INFO 8
#define HDSP_SET_RB_TYPE 10
#define HDSP_GET_RESOURCE 20
#define HDSP_SET_DEVICE 21
#define HDSP_SET_PARAMS 24
#define HDSP_GET_PARAMS 25
#define HDSP_QUERY_VALUES 26
#define HDSP_GET_PARAM_INFO 27
#define HDSP_GET_RES_BY_NAME 28
#define HDSP_SET_RB_FORMAT 29
#define HRB_FROMMIPS 1
#define HRB_STRLEN 20
#define RBHEADER_SIZE 4
#define IP64_RB_BYTES (512 * 1024)
#define IP64_AUDIO_PORTS 4
typedef struct { int head, tail, intreq, fillpt; } rbheader_t;
typedef struct { char name[HRB_STRLEN]; int version; } hdsp_setrbinfo_t;
typedef struct { int nlocs; char direction; } hdsp_acquireaudiorb_t;
typedef struct { char name[80]; int resources[8], nres; } hdsp_getresource_t;
typedef struct {
    ALvalue set;
    int vers, res, param, setsize, pad[8];
} hdsp_queryset_t;
#endif

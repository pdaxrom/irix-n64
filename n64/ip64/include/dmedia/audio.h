/* IP64 playback subset of the IRIX o32 Audio Library interface. */
#ifndef IP64_DMEDIA_AUDIO_H
#define IP64_DMEDIA_AUDIO_H

#define AL_MONO 1
#define AL_STEREO 2
#define AL_SAMPLE_8 1
#define AL_SAMPLE_16 2
#define AL_SAMPLE_24 4
#define AL_SAMPFMT_TWOSCOMP 1
#define AL_SAMPFMT_FLOAT 32
#define AL_SAMPFMT_DOUBLE 64

#define AL_MAX_STRLEN 32
#define AL_MAX_PBUFSIZE 64
#define AL_DEFAULT_DEVICE 1
#define AL_DEFAULT_INPUT 9
#define AL_DEFAULT_OUTPUT 10
#define AL_SYSTEM 11
#define AL_PARAM_BIT 0x10000000
#define AL_RESOURCE (AL_PARAM_BIT | 1)
#define AL_INTERFACE (AL_PARAM_BIT | 2)
#define AL_CHANNELS (AL_PARAM_BIT | 4)
#define AL_PORT_COUNT (AL_PARAM_BIT | 5)
#define AL_MAX_PORTS (AL_PARAM_BIT | 6)
#define AL_UNUSED_PORTS (AL_PARAM_BIT | 7)
#define AL_MAX_SETSIZE (AL_PARAM_BIT | 8)
#define AL_DEVICES (AL_PARAM_BIT | 12)
#define AL_RATE (AL_PARAM_BIT | 13)
#define AL_RATE_FRACTION_N (AL_PARAM_BIT | 14)
#define AL_RATE_FRACTION_D (AL_PARAM_BIT | 15)
#define AL_MASTER_CLOCK (AL_PARAM_BIT | 17)
#define AL_TYPE (AL_PARAM_BIT | 18)
#define AL_NAME (AL_PARAM_BIT | 19)
#define AL_GAIN (AL_PARAM_BIT | 25)
#define AL_PORTS (AL_PARAM_BIT | 26)
#define AL_GAIN_REF (AL_PARAM_BIT | 27)
#define AL_WORDSIZE (AL_PARAM_BIT | 28)
#define AL_MUTE (AL_PARAM_BIT | 29)
#define AL_LABEL (AL_PARAM_BIT | 31)
#define AL_REF_NONE 0
#define AL_NO_CHANGE (-1LL)
#define AL_NEG_INFINITY (-0x7fffffffffffffffLL - 1)
#define AL_NO_CHANGE_BIT 1
#define AL_NEG_INFINITY_BIT 2

#define AL_TYPE_BIT 0x20000000
#define AL_RESOURCE_TYPE (AL_TYPE_BIT | 0)
#define AL_SYSTEM_TYPE (AL_TYPE_BIT | 1)
#define AL_DEVICE_TYPE (AL_TYPE_BIT | 2)
#define AL_PORT_TYPE (AL_TYPE_BIT | 3)
#define AL_INTERFACE_TYPE (AL_TYPE_BIT | 7)
#define AL_MCLK_TYPE (AL_TYPE_BIT | 9)
#define AL_CRYSTAL_MCLK_TYPE (AL_TYPE_BIT | 10)
#define AL_LINE_IF_TYPE (AL_TYPE_BIT | 14)
#define AL_FIXED_MCLK_TYPE (AL_TYPE_BIT | 18)
#define AL_ANALOG_IF_TYPE (AL_TYPE_BIT | 20)
#define AL_INPUT_PORT_TYPE (AL_TYPE_BIT | 23)
#define AL_OUTPUT_PORT_TYPE (AL_TYPE_BIT | 24)
#define AL_INPUT_DEVICE_TYPE (AL_TYPE_BIT | 27)
#define AL_OUTPUT_DEVICE_TYPE (AL_TYPE_BIT | 28)

#define AL_INT32_ELEM 0x10
#define AL_RESOURCE_ELEM 0x11
#define AL_FIXED_ELEM 0x21
#define AL_CHAR_ELEM 0x80
#define AL_VECTOR_VAL 1
#define AL_SCALAR_VAL 2
#define AL_SET_VAL 3
#define AL_STRING_VAL 4
#define AL_GET_OP 1
#define AL_SET_OP 2
#define AL_QUERY_OP 4
#define AL_INVALID_PARAM (-1)
#define AL_INVALID_VALUE (-2)

#define AL_BAD_NOT_IMPLEMENTED 0
#define AL_BAD_PORT 1
#define AL_BAD_CONFIG 2
#define AL_BAD_DEVICE 3
#define AL_BAD_RESOURCE 3
#define AL_BAD_DEVICE_ACCESS 4
#define AL_BAD_DIRECTION 5
#define AL_BAD_OUT_OF_MEM 6
#define AL_BAD_NO_PORTS 7
#define AL_BAD_WIDTH 8
#define AL_BAD_ILLEGAL_STATE 9
#define AL_BAD_QSIZE 10
#define AL_BAD_FILLPOINT 11
#define AL_BAD_BUFFER_NULL 12
#define AL_BAD_COUNT_NEG 13
#define AL_BAD_PVBUFFER 14
#define AL_BAD_BUFFERLENGTH_NEG 15
#define AL_BAD_BUFFERLENGTH_ODD 16
#define AL_BAD_CHANNELS 17
#define AL_BAD_PARAM 18
#define AL_BAD_SAMPFMT 19
#define AL_BAD_RATE 20
#define AL_BAD_TRANSFER_SIZE 21
#define AL_BAD_FLOATMAX 22
#define AL_BAD_PORTSTYLE 23
#define AL_BAD_BUFFERLENGTH 24
#define AL_BAD_NOT_FOUND 25
#define AL_BAD_PERMISSIONS 26
#define AL_MAX_ERROR 26

typedef int ALresource;
typedef long long ALfixed;
typedef union { int i; ALfixed ll; void *ptr; } ALvalue;
typedef struct {
    int param, dummy;
    ALvalue value;
    short sizeIn, size2In, sizeOut, size2Out;
} ALpv;
typedef struct {
    int resource, param, valueType, elementType, maxElems, maxElems2;
    char name[AL_MAX_STRLEN];
    ALvalue initial, min, max, minDelta, maxDelta;
    int specialVals, operations, space[15];
} ALparamInfo;

#ifndef _KERNEL
#ifdef __cplusplus
extern "C" {
#endif
typedef struct _ALconfig *ALconfig;
typedef struct _ALport *ALport;
typedef void (*ALerrfunc)(long, const char *, ...);
#define AL_PRINT_ERRORS ((ALerrfunc)1)
#define AL_NO_ERRORS ((ALerrfunc)0)
#define alFixedToInt(x) ((int)((x) >> 32))
#define alIntToFixed(x) ((ALfixed)(x) * 4294967296LL)

ALfixed alDoubleToFixed(double);
double alFixedToDouble(ALfixed);
ALerrfunc alSetErrorHandler(ALerrfunc);
char *alGetErrorString(int);
int alGetParams(int, ALpv *, int);
int alSetParams(int, ALpv *, int);
int alQueryValues(int, int, ALvalue *, int, ALpv *, int);
int alGetParamInfo(int, int, ALparamInfo *);
int alIsSubtype(int, int);
int alGetResourceByName(int, char *, int);
ALconfig alNewConfig(void);
int alFreeConfig(ALconfig);
int alSetConfig(ALport, ALconfig);
ALconfig alGetConfig(ALport);
int alSetQueueSize(ALconfig, int);
int alGetQueueSize(ALconfig);
int alSetChannels(ALconfig, int);
int alGetChannels(ALconfig);
int alSetWidth(ALconfig, int);
int alGetWidth(ALconfig);
int alSetSampFmt(ALconfig, int);
int alGetSampFmt(ALconfig);
int alSetFloatMax(ALconfig, double);
double alGetFloatMax(ALconfig);
int alSetLimiting(ALconfig, int);
int alGetLimiting(ALconfig);
int alSetDevice(ALconfig, int);
int alGetDevice(ALconfig);
ALport alOpenPort(const char *, const char *, ALconfig);
int alClosePort(ALport);
int alGetResource(ALport);
int alGetFD(ALport);
int alGetFilled(ALport);
int alGetFillable(ALport);
int alGetFillPoint(ALport);
int alSetFillPoint(ALport, int);
int alWriteFrames(ALport, void *, int);
int alWriteBuffers(ALport, void **, int *, int);
int alZeroFrames(ALport, int);

/* Earlier AL clients count interleaved samples instead of frames. */
#define AL_RATE_22050 22050
#define AL_RATE_32000 32000
#define AL_RATE_44100 44100
#define AL_RATE_48000 48000
#define AL_OUTPUT_RATE 4
#define AL_LEFT_SPEAKER_GAIN 5
#define AL_RIGHT_SPEAKER_GAIN 6
#define AL_OUTPUT_COUNT 8
#define AL_UNUSED_COUNT 9
#define AL_SPEAKER_MUTE_CTL 16
#define AL_SPEAKER_MUTE_OFF 0
#define AL_SPEAKER_MUTE_ON 1
ALconfig ALnewconfig(void);
int ALfreeconfig(ALconfig);
ALconfig ALgetconfig(ALport);
int ALsetconfig(ALport, ALconfig);
long ALgetqueuesize(ALconfig);
int ALsetqueuesize(ALconfig, long);
long ALgetchannels(ALconfig);
int ALsetchannels(ALconfig, long);
long ALgetwidth(ALconfig);
int ALsetwidth(ALconfig, long);
long ALgetsampfmt(ALconfig);
int ALsetsampfmt(ALconfig, long);
double ALgetfloatmax(ALconfig);
int ALsetfloatmax(ALconfig, double);
ALport ALopenport(const char *, const char *, ALconfig);
int ALcloseport(ALport);
int ALgetfd(ALport);
long ALgetfilled(ALport);
long ALgetfillable(ALport);
int ALsetfillpoint(ALport, long);
long ALgetfillpoint(ALport);
int ALwritesamps(ALport, void *, long);
int ALgetparams(long, long *, long);
int ALsetparams(long, long *, long);
ALerrfunc ALseterrorhandler(ALerrfunc);
#ifdef __cplusplus
}
#endif
#endif
#endif

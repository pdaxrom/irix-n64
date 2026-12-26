/* Standalone tests of the exact descriptor decoder linked into IP64. */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "hidreport.h"
#include "hid-fixtures.h"
#define HZ 100
#include "keyrepeat.h"

static void
repeat(void)
{
    struct ip64_repeat r;
    unsigned start = UINT_MAX - 20;
    ip64_repeat_start(&r, 4, start);
    assert(!ip64_repeat_due(&r, start + 49));
    assert(ip64_repeat_due(&r, start + 50));
    assert(!ip64_repeat_due(&r, start + 53));
    assert(ip64_repeat_due(&r, start + 54));
    /* Backpressure cannot build a backlog of overdue repeats. */
    assert(ip64_repeat_due(&r, start + 200));
    assert(!ip64_repeat_due(&r, start + 201));
    ip64_repeat_start(&r, 42, start + 202);
    assert(r.key == 42 && !ip64_repeat_due(&r, start + 204));
    r.key = 0;
    assert(!ip64_repeat_due(&r, start + 300));
}

static struct hid_map map;
#define PARSE(d) hid_parse(&map, d, sizeof(d))
#define DECODE(i,d,s) hid_decode(&map, i, d, sizeof(d), &s)

static struct hid_sample
sample(unsigned fn, unsigned kind)
{
    struct hid_sample s;
    memset(&s, 0, sizeof(s));
    assert(fn < map.functions && map.kind[fn] == kind);
    s.state.kind = kind;
    s.contact = 1;
    return s;
}

static void
keyboard(void)
{
    unsigned char key[] = {0x12,0,4,40,0,0,0,0};
    struct hid_sample k;
    assert(PARSE(hid_keyboard));
    k = sample(0, IP64_HID_KEYBOARD);
    assert(DECODE(0,key,k) && k.state.keys[28] == 0x12);
    assert(IP64_KEY_DOWN(&k.state,4) && IP64_KEY_DOWN(&k.state,40));
    key[2] = 1;
    assert(!DECODE(0,key,k) && IP64_KEY_DOWN(&k.state,4));
    memset(key, 0, sizeof(key));
    assert(DECODE(0,key,k) && !k.state.keys[28] && !IP64_KEY_DOWN(&k.state,4));
    hid_boot(&map, IP64_HID_KEYBOARD);
    key[7] = 5;
    assert(DECODE(0,key,k) && IP64_KEY_DOWN(&k.state,5));
}

static void
leds(void)
{
    unsigned char buf[HID_MAX_PACKET + 1];
    unsigned i;
    /* Another application owns data on the same Output ID. */
    const unsigned char mixed[] = {
        6,0,255, 9,1, 0xa1,1, 0x75,8, 0x95,1, 9,2, 0x91,2, 0xc0
    };
    unsigned char shared[sizeof(hid_keyboard) + sizeof(mixed)];
    const unsigned char split_leds[] = {
        5,1, 9,6, 0xa1,1, 0x85,1, 5,7, 9,4, 0x15,0, 0x25,1, 0x75,1, 0x95,1, 0x81,2,
        5,8, 9,1, 0x91,2, 0x85,2, 9,2, 0x91,2,
        0x85,3, 9,3, 0x75,8, 0x95,64, 0x91,2, 0xc0
    };
    assert(PARSE(hid_keyboard) && map.outputs == 1);
    assert(map.output[0].mask == 7 && map.output[0].id == 0);
    for (i = 0; i <= 7; ++i) {
        memset(buf, 0xff, sizeof(buf));
        assert(hid_encode_leds(map.output, i, buf) == 1);
        assert(buf[0] == i && buf[1] == 0xff);
    }
    hid_boot(&map, IP64_HID_KEYBOARD);
    assert(map.outputs == 1 && hid_encode_leds(map.output, 5, buf) == 1 && buf[0] == 5);
    hid_boot(&map, IP64_HID_MOUSE);
    assert(!map.outputs);
    assert(PARSE(hid_combo) && map.outputs == 1);
    assert(map.output[0].function == 0 && map.output[0].id == 9);
    assert(hid_encode_leds(map.output, HID_LED_CAPS | HID_LED_NUM, buf) == 3);
    assert(buf[0] == 9 && buf[1] == 0x40 && buf[2] == 1);
    assert(hid_encode_leds(map.output, HID_LED_SCROLL, buf) == 3);
    assert(buf[0] == 9 && buf[1] == 0x80 && buf[2] == 0);
    memcpy(shared, hid_keyboard, sizeof(hid_keyboard));
    memcpy(shared + sizeof(hid_keyboard), mixed, sizeof(mixed));
    assert(PARSE(shared) && !map.outputs);
    assert(PARSE(split_leds) && map.outputs == 2);
    assert(map.output[0].mask == HID_LED_NUM && map.output[1].mask == HID_LED_CAPS);
    assert(hid_encode_leds(&map.output[1], HID_LED_CAPS, buf) == 2);
    assert(buf[0] == 2 && buf[1] == 1);
}

static void
pointer(void)
{
    const unsigned char mouse[] = {0x15,253,127,255};
    struct hid_sample m, pending;
    assert(PARSE(hid_mouse));
    m = sample(0, IP64_HID_MOUSE);
    assert(DECODE(0,mouse,m) && m.state.buttons == 0x15);
    assert(m.state.dx == -3 && m.state.dy == 127 && m.state.wheel == -1);
    pending = m;
    hid_merge_motion(&m.state, &pending.state);
    assert(m.state.dx == -6 && m.state.dy == 254 && m.state.wheel == -2);
    m.state.dy = INT_MAX;
    assert(DECODE(0,mouse,m) && m.state.dy == INT_MAX);
    hid_boot(&map, IP64_HID_MOUSE);
    m = sample(0, IP64_HID_MOUSE);
    assert(hid_decode(&map,0,mouse,3,&m) && m.state.buttons == 5 && !m.state.wheel);
}

static void
gamepad(void)
{
    unsigned char pad[] = {5,0,0x81,127,129};
    /* Two signed 12-bit axes straddling a byte, after an ignored field. */
    const unsigned char joystick[] = {
        5,1, 9,4, 0xa1,1, 0xa4, 6,0,255, 9,0, 0x75,8, 0x95,1, 0x81,2, 0xb4,
        9,48, 9,49, 0x16,0,248, 0x26,255,7, 0x75,12, 0x95,2, 0x81,2, 0xc0
    };
    const unsigned char packed[] = {0xff,0,0xf8,0x7f};
    struct hid_sample g;
    assert(PARSE(hid_pad));
    g = sample(0, IP64_HID_GAMEPAD);
    assert(DECODE(0,pad,g) && g.state.buttons == 256 && g.state.hat == 7);
    assert(g.state.axis[0] == 127 && g.state.axis[1] == -127);
    pad[2] = 0;
    assert(DECODE(0,pad,g) && g.state.hat == -1);
    assert(PARSE(joystick));
    assert(DECODE(0,packed,g) && g.state.axis[0] == -2048 && g.state.axis[1] == 2047);
}

static void
combined(void)
{
    unsigned char key[] = {1,16,1,0,0,0,0,128};
    unsigned char finger[] = {2,1,255,0,7,0};
    unsigned char both[sizeof(hid_keyboard) + sizeof(hid_mouse)];
    unsigned char shared[] = {0,0,4,0,0,0,0,0,1,0,8,2};
    struct hid_sample k, m;
    assert(PARSE(hid_combo) && map.functions == 2);
    k = sample(0, IP64_HID_KEYBOARD);
    m = sample(1, IP64_HID_MOUSE);
    assert(!DECODE(1,key,m) && !DECODE(0,finger,k));
    assert(!hid_decode(&map,0,key,sizeof(key)-1,&k));
    assert(DECODE(0,key,k) && IP64_KEY_DOWN(&k.state,4) &&
           IP64_KEY_DOWN(&k.state,8) && IP64_KEY_DOWN(&k.state,55));
    key[0] = 77;
    assert(!DECODE(0,key,k) && k.state.sequence == 1);
    assert(DECODE(1,finger,m) && !m.state.dx && !m.state.dy);
    finger[2] = 3;
    finger[3] = 1;
    finger[4] = 0;
    assert(DECODE(1,finger,m) && m.state.dx == 4 && m.state.dy == -7);
    finger[1] = 0;
    assert(DECODE(1,finger,m));
    finger[1] = 1;
    finger[2] = 247;
    assert(DECODE(1,finger,m) && m.state.dx == 4);
    /* Two applications can also occupy the same unnumbered report. */
    memcpy(both, hid_keyboard, sizeof(hid_keyboard));
    memcpy(both + sizeof(hid_keyboard), hid_mouse, sizeof(hid_mouse));
    assert(PARSE(both) && map.functions == 2);
    m = sample(1, IP64_HID_MOUSE);
    assert(DECODE(0,shared,k) && DECODE(1,shared,m));
    assert(IP64_KEY_DOWN(&k.state,4) && !IP64_KEY_DOWN(&k.state,8));
    assert(m.state.buttons == 1 && m.state.dy == 8 && m.state.wheel == 2);
}

static void
split(void)
{
    const unsigned char banks[] = {
        5,1, 9,6, 0xa1,1, 5,7, 0x85,1, 0x19,0, 0x29,101, 0x15,0, 0x25,101,
        0x75,8, 0x95,1, 0x81,0, 0x85,2, 9,104, 0x25,1, 0x75,1, 0x81,2, 0xc0,
        6,0,255, 9,1, 0xa1,1, 0x85,3, 0x75,8, 0x95,128, 0x81,2, 0xc0
    };
    const unsigned char first[] = {1,4}, second[] = {2,1};
    struct hid_sample k;
    assert(PARSE(banks));
    k = sample(0, IP64_HID_KEYBOARD);
    assert(DECODE(0,second,k) && DECODE(0,first,k));
    assert(IP64_KEY_DOWN(&k.state,4) && IP64_KEY_DOWN(&k.state,104));
}

static void
invalid(void)
{
    unsigned char malformed[] = {5,1,9,6,0xa1,1,0x85,0,0xc0};
    unsigned char huge[] = {5,1,9,6,0xa1,1,5,7,9,4,0x75,8,0x97,255,255,255,255,0x81,2,0xc0};
    unsigned char data[64] = {0}, out[HID_MAX_PACKET];
    unsigned char buf[sizeof(hid_combo)];
    unsigned i, j, fn;
    assert(!PARSE(malformed) && !PARSE(huge));
    for (i = 0; i < sizeof(hid_mouse); ++i)
        assert(!hid_parse(&map,hid_mouse,i));
    /* Perturb every byte of a valid composite descriptor. Unsupported
     * layouts may be rejected or skipped, but never read outside a packet. */
    for (i = 0; i < sizeof(buf); ++i)
        for (j = 0; j < 256; ++j) {
            memcpy(buf, hid_combo, sizeof(buf));
            buf[i] = j;
            if (!PARSE(buf)) continue;
            for (fn = 0; fn < map.outputs; ++fn)
                assert(hid_encode_leds(&map.output[fn], 7, out) <= sizeof(out));
            for (fn = 0; fn < map.functions; ++fn) {
                struct hid_sample s = sample(fn, map.kind[fn]);
                data[0] = 1;
                (void)DECODE(fn,data,s);
                data[0] = 2;
                (void)DECODE(fn,data,s);
            }
        }
}

int
main(void)
{
    repeat();
    keyboard();
    leds();
    pointer();
    gamepad();
    combined();
    split();
    invalid();
    puts("HID decoder tests passed");
    return 0;
}

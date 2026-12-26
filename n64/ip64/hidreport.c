/* USB HID 1.11, sections 6.2.2 and 8. Input and Output have independent
 * bit cursors for each Report ID. Feature items advance neither. */
#include "hidreport.h"
#ifdef _KERNEL
#include <sys/types.h>
#include <sys/systm.h>
#define CLEAR(p) bzero(p, sizeof(*(p)))
#else
#include <string.h>
#define CLEAR(p) memset(p, 0, sizeof(*(p)))
#endif

#define DESKTOP 1
#define KEYS 7
#define LEDS 8
#define BUTTON 9
#define DIGITIZER 13
#define USAGE(page,id) (((page) << 16) | (id))
#define VARIABLE 2
#define RELATIVE 4
#define KEY_ARRAY 8
#define MAX_BITS (HID_MAX_PACKET * 8)
#define NONE HID_MAX_FUNCTIONS

struct globals {
    unsigned page, size, count, id;
    int min, max;
};
struct locals {
    unsigned usage[32], n, first, last;
    int range;
};

static unsigned
function_kind(unsigned usage)
{
    switch (usage) {
    case USAGE(DESKTOP, 6):
    case USAGE(DESKTOP, 7): return IP64_HID_KEYBOARD;
    case USAGE(DESKTOP, 1):
    case USAGE(DESKTOP, 2):
    case USAGE(DIGITIZER, 5): return IP64_HID_MOUSE;
    case USAGE(DESKTOP, 4):
    case USAGE(DESKTOP, 5):
    case USAGE(DESKTOP, 8): return IP64_HID_GAMEPAD;
    default: return 0;
    }
}

static int
supported(unsigned kind, unsigned page, unsigned usage)
{
    if (kind == IP64_HID_KEYBOARD) return page == KEYS && usage <= 255;
    if (page == BUTTON) return usage >= 1 && usage <= 32;
    if (kind == IP64_HID_MOUSE)
        return (page == DESKTOP && (usage == 0x30 || usage == 0x31 || usage == 0x38)) ||
               (page == DIGITIZER && usage == 0x42);
    return page == DESKTOP && ((usage >= 0x30 && usage <= 0x37) || usage == 0x39);
}

static int
add_input(struct hid_map *m, struct globals *g, struct locals *l,
          unsigned fn, unsigned flags)
{
    unsigned i, j, start, kind, u, page, usage, count;
    struct hid_field *f;
    if (!g->size || !g->count || g->count > 65535u / g->size)
        return 0;
    for (i = 0; i < m->reports && m->report[i].id != g->id; ++i) {}
    if (i == m->reports) {
        if (i == HID_MAX_REPORTS) return 0;
        m->report[i].id = g->id;
        ++m->reports;
    }
    start = m->report[i].bits;
    if (start + g->size * g->count > 65535) return 0;
    m->report[i].bits += g->size * g->count;
    if (m->report[i].bits > MAX_BITS || fn == NONE ||
        (flags & 1) || g->size > 32 || (!l->range && !l->n))
        return 1;
    if (l->range && (l->range != 2 || l->last < l->first ||
                     (l->last >> 16) != (l->first >> 16))) return 0;
    kind = m->kind[fn];
    for (j = 0; j < g->count; j += count) {
        count = 1;
        if (l->range) {
            if (j > l->last - l->first) break;
            u = l->first + j;
        } else {
            if (j >= l->n) break;
            u = l->usage[j];
        }
        page = u >> 16;
        usage = u & 65535;
        if (!(flags & VARIABLE)) {
            if (page != KEYS || kind != IP64_HID_KEYBOARD || g->size > 16) break;
            count = g->count;
        } else if (l->range && (page == BUTTON || page == KEYS)) {
            count = l->last - u + 1;
            if (count > g->count - j) count = g->count - j;
        }
        if (!supported(kind, page, usage)) continue;
        /* Only follow the first finger of a parallel touchpad report. */
        if (kind == IP64_HID_MOUSE && page != BUTTON && !(flags & RELATIVE)) {
            for (i = 0; i < m->fields_used; ++i) {
                f = &m->fields[i];
                if (f->function == fn && f->id == g->id &&
                    f->page == page && f->usage == usage) break;
            }
            if (i < m->fields_used) continue;
        }
        if (m->fields_used == HID_MAX_FIELDS) return 0;
        f = &m->fields[m->fields_used++];
        f->bit = start + j * g->size;
        f->size = g->size;
        f->count = count;
        f->id = g->id;
        f->function = fn;
        f->page = page;
        f->usage = usage;
        f->flags = flags & VARIABLE ? flags & RELATIVE : KEY_ARRAY;
        f->min = g->min;
        f->max = g->max;
    }
    return 1;
}

/* SET_REPORT replaces a whole report. Skip an ID if it also controls
 * unrelated outputs, without losing input or other LED report IDs. */
static void
add_output(struct hid_map *m, struct globals *g, struct locals *l,
           unsigned fn, unsigned flags)
{
    struct hid_output *r;
    unsigned i, start, u, index;
    for (i = 0; i < m->outputs && m->output[i].id != g->id; ++i) {}
    if (i == HID_MAX_OUTPUTS) return;
    r = &m->output[i];
    if (i == m->outputs) {
        r->id = g->id;
        ++m->outputs;
    }
    start = r->bits;
    if (start > MAX_BITS) return;
    if (!g->size || !g->count || g->count > (MAX_BITS - start) / g->size)
        goto skip;
    r->bits += g->size * g->count;
    if (flags & 1) return; /* constant padding */
    if (fn == NONE || m->kind[fn] != IP64_HID_KEYBOARD ||
        (flags & (VARIABLE | RELATIVE)) != VARIABLE ||
        (r->mask && r->function != fn)) goto skip;
    r->function = fn;
    for (i = 0; i < g->count; ++i) {
        if (l->range) {
            if (l->range != 2 || l->first > l->last || i > l->last - l->first)
                goto skip;
            u = l->first + i;
        } else {
            if (i >= l->n) goto skip;
            u = l->usage[i];
        }
        /* Standard keyboard LEDs include Compose and Kana, both off. */
        if (u < USAGE(LEDS,1) || u > USAGE(LEDS,5)) goto skip;
        index = u - USAGE(LEDS,1);
        if (index >= 3) continue;
        if (r->mask & (1u << index)) goto skip;
        r->bit[index] = start + i * g->size;
        r->mask |= 1u << index;
    }
    return;
skip:
    r->bits = MAX_BITS + 1;
}

int
hid_parse(struct hid_map *m, const unsigned char *p, unsigned len)
{
    struct globals g, stack[4];
    struct locals l;
    unsigned app[12], depth = 0, sp = 0, fn = NONE;
    unsigned tag, n, i, j, v, kind;
    int sv;
    CLEAR(m);
    CLEAR(&g);
    CLEAR(&l);
    while (len) {
        tag = *p++;
        --len;
        if (tag == 0xfe) {
            if (len < 2 || len < 2u + p[0]) return 0;
            n = 2 + p[0];
            p += n;
            len -= n;
            continue;
        }
        n = tag & 3;
        if (n == 3) n = 4;
        if (n > len) return 0;
        v = 0;
        for (i = 0; i < n; ++i) v |= (unsigned)*p++ << (8*i);
        len -= n;
        sv = (int)v;
        if (n && n < 4 && (v & (1u << (n*8 - 1)))) sv = (int)(v | (~0u << (n*8)));
        if ((tag & 12) == 8 && n != 4) v |= g.page << 16;
        switch (tag & 0xfc) {
        case 0x04: g.page = v; break;
        case 0x14: g.min = sv; break;
        case 0x24: g.max = g.min < 0 ? sv : (int)v; break;
        case 0x74: g.size = v; break;
        case 0x84:
            if (!v || v > 255) return 0;
            m->numbered = 1;
            g.id = v;
            break;
        case 0x94: g.count = v; break;
        case 0xa4:
            if (sp == 4) return 0;
            stack[sp++] = g;
            break;
        case 0xb4:
            if (!sp) return 0;
            g = stack[--sp];
            break;
        case 0x08:
            if (l.n == 32) return 0;
            l.usage[l.n++] = v;
            break;
        case 0x18: l.first = v; l.range = 1; break;
        case 0x28:
            if (l.range != 1) return 0;
            l.last = v;
            l.range = 2;
            break;
        case 0xa0:
            if (depth == 12) return 0;
            app[depth++] = fn;
            if (v == 1) {
                fn = NONE;
                kind = function_kind(l.n ? l.usage[0] : 0);
                if (kind && m->functions < HID_MAX_FUNCTIONS) {
                    fn = m->functions++;
                    m->kind[fn] = kind;
                }
            }
            break;
        case 0xc0:
            if (!depth) return 0;
            fn = app[--depth];
            break;
        case 0x80:
            if (!depth || !add_input(m, &g, &l, fn, v)) return 0;
            break;
        case 0x90:
            add_output(m, &g, &l, fn, v);
            break;
        }
        if (!(tag & 12)) CLEAR(&l);
    }
    if (depth || sp || !m->fields_used) return 0;
    for (i = 0; i < m->reports; ++i) {
        if (m->numbered && !m->report[i].id) return 0;
        /* A vendor report may span multiple packets. Skip only its ID. */
        if (m->report[i].bits <= MAX_BITS - 8*m->numbered) continue;
        for (j = n = 0; j < m->fields_used; ++j)
            if (m->fields[j].id != m->report[i].id)
                m->fields[n++] = m->fields[j];
        m->fields_used = n;
    }
    for (i = n = 0; i < m->outputs; ++i) {
        struct hid_output *r = &m->output[i];
        if (r->mask && r->bits <= MAX_BITS - 8*m->numbered &&
            (!m->numbered || r->id)) m->output[n++] = *r;
    }
    m->outputs = n;
    return m->fields_used != 0;
}

/* A numbered report carries its ID in both wValue and the data stage. */
unsigned
hid_encode_leds(const struct hid_output *r, unsigned leds, unsigned char *data)
{
    unsigned i, n = (r->bits + 7) / 8;
    if (r->id) *data++ = r->id;
    for (i = 0; i < n; ++i) data[i] = 0;
    for (i = 0; i < 3; ++i)
        if (leds & r->mask & (1u << i))
            data[r->bit[i] / 8] |= 1u << (r->bit[i] % 8);
    return n + (r->id != 0);
}

/* The two fixed boot layouts are used only after successful SET_PROTOCOL. */
void
hid_boot(struct hid_map *m, unsigned kind)
{
    static const struct hid_field keyboard[] = {
        {0,8,0,0,1,0,KEYS,224,0,1}, {16,6,0,0,8,KEY_ARRAY,KEYS,0,0,255}
    };
    static const struct hid_field mouse[] = {
        {0,3,0,0,1,0,BUTTON,1,0,1}, {8,1,0,0,8,RELATIVE,DESKTOP,48,-127,127},
        {16,1,0,0,8,RELATIVE,DESKTOP,49,-127,127}
    };
    unsigned i;
    CLEAR(m);
    m->reports = m->functions = 1;
    m->kind[0] = kind;
    m->report[0].bits = kind == IP64_HID_KEYBOARD ? 64 : 24;
    if (kind == IP64_HID_KEYBOARD) {
        m->outputs = 1;
        m->output[0].bits = 8;
        m->output[0].mask = HID_LED_NUM | HID_LED_CAPS | HID_LED_SCROLL;
        for (i = 0; i < 3; ++i) m->output[0].bit[i] = i;
    }
    m->fields_used = kind == IP64_HID_KEYBOARD ? 2 : 3;
    for (i = 0; i < m->fields_used; ++i)
        m->fields[i] = kind == IP64_HID_KEYBOARD ? keyboard[i] : mouse[i];
}

static int
extract(const unsigned char *p, const struct hid_field *f, unsigned j)
{
    unsigned i, bit = f->bit + f->size*j, v = 0;
    for (i = 0; i < f->size; ++i, ++bit)
        v |= (unsigned)((p[bit/8] >> (bit%8)) & 1) << i;
    if (f->min < 0 && f->size < 32 && (v & (1u << (f->size-1))))
        v |= ~0u << f->size;
    return (int)v;
}

/* Array reports replace only their own range. Preserve modifiers and
 * independent key banks carried on other report IDs. */
static void
clear_array(unsigned char *keys, const struct hid_field *f)
{
    unsigned first = f->usage, span = (unsigned)f->max - (unsigned)f->min;
    unsigned last = span < 223 && first + span < 224 ? first + span : 223;
    while (first <= last && (first & 7)) {
        keys[first/8] &= ~(1u << (first%8));
        ++first;
    }
    for (; first + 7 <= last; first += 8) keys[first/8] = 0;
    for (; first <= last; ++first) keys[first/8] &= ~(1u << (first%8));
}

/* Saturate accumulated mouse motion between reads. */
static int
motion(int total, int now, int old)
{
    long long v = (long long)total + now - old;
    return v > 2147483647 ? 2147483647 : v < -2147483647 ? -2147483647 : (int)v;
}

void
hid_merge_motion(struct ip64_hid_state *now, const struct ip64_hid_state *pending)
{
    now->dx = motion(pending->dx, now->dx, 0);
    now->dy = motion(pending->dy, now->dy, 0);
    now->wheel = motion(pending->wheel, now->wheel, 0);
}

int
hid_decode(const struct hid_map *m, unsigned fn, const unsigned char *p,
           unsigned len, struct hid_sample *s)
{
    unsigned i, j, id, usage, touched = 0, absolute = 0, contact;
    int x = 0, y = 0, v;
    struct ip64_hid_state *st = &s->state;
    const struct hid_field *f;
    if (!len || len > HID_MAX_PACKET || fn >= m->functions || st->kind != m->kind[fn])
        return 0;
    id = m->numbered ? *p++ : 0;
    for (i = 0; i < m->reports && m->report[i].id != id; ++i) {}
    if (i == m->reports || m->report[i].bits > (len - m->numbered)*8) return 0;
    contact = s->contact;
    for (i = 0; i < m->fields_used; ++i) {
        f = &m->fields[i];
        if (f->function != fn || f->id != id) continue;
        touched = 1;
        if (f->flags & KEY_ARRAY) {
            /* Do not turn rollover into spurious key releases. */
            for (j = 0; j < f->count; ++j) {
                v = extract(p, f, j);
                if (v >= 1 && v <= 3) return 0;
            }
            clear_array(st->keys, f);
        }
        for (j = 0; j < f->count; ++j) {
            usage = f->usage + j;
            v = extract(p, f, j);
            if (f->page == KEYS) {
                if (f->flags & KEY_ARRAY) {
                    if (v < f->min || v > f->max) continue;
                    usage = (unsigned)v - (unsigned)f->min + f->usage;
                    if (usage >= 224) continue;
                    v = 1;
                }
                if (usage < 4 || usage > 255) continue;
                if (v) st->keys[usage/8] |= 1u << (usage%8);
                else st->keys[usage/8] &= ~(1u << (usage%8));
            } else if (f->page == BUTTON) {
                if (usage > 32) break;
                if (v) st->buttons |= 1u << (usage-1);
                else st->buttons &= ~(1u << (usage-1));
            } else if (st->kind == IP64_HID_GAMEPAD) {
                if (usage == 0x39)
                    st->hat = v >= f->min && v <= f->max &&
                        (unsigned)v - (unsigned)f->min < 8 ? (int)((unsigned)v - (unsigned)f->min) : -1;
                else st->axis[usage-0x30] = v;
            } else if (f->page == DIGITIZER) contact = v != 0;
            else if (usage == 0x38) st->wheel = motion(st->wheel, v, 0);
            else if (!(f->flags & RELATIVE)) {
                if (usage == 0x30) { x = v; absolute |= 1; }
                else { y = v; absolute |= 2; }
            } else if (usage == 0x30) st->dx = motion(st->dx, v, 0);
            else st->dy = motion(st->dy, v, 0);
        }
    }
    if (!touched) return 0;
    if (!contact) s->absolute = 0;
    if (contact && absolute == 3) {
        if (s->absolute) {
            st->dx = motion(st->dx, x, s->x);
            st->dy = motion(st->dy, y, s->y);
        }
        s->absolute = 1;
        s->x = x;
        s->y = y;
    }
    s->contact = contact;
    ++st->sequence;
    return 1;
}

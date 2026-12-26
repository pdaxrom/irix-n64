/* TV console autorepeat. Use kernel ticks, independent of the device's
 * report rate. A late poll emits one key and starts a fresh interval. */
#ifndef IP64_KEYREPEAT_H
#define IP64_KEYREPEAT_H

struct ip64_repeat {
    unsigned key, due;
};

static void
ip64_repeat_start(struct ip64_repeat *r, unsigned key, unsigned now)
{
    r->key = key;
    r->due = now + (HZ + 1) / 2;
}

static int
ip64_repeat_due(struct ip64_repeat *r, unsigned now)
{
    if (!r->key || (int)(now - r->due) < 0) return 0;
    r->due = now + (HZ + 24) / 25;
    return 1;
}
#endif

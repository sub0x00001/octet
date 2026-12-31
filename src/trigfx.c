#include "trigfx.h"

#include <string.h>

#define REST 8                  /* a finger only lying on the trigger */

static void tick(trigfx *t, long now, int ms, float v) { t->tick_until = now + ms; t->tick = v; }

/* On and off at hz where a hand can tell the beats apart; steady above. */
static float beat(float v, int hz, long now)
{
    if (hz <= 0 || hz > 25) return v;
    return now * hz * 2 / 1000 % 2 ? 0 : v;
}

float trigfx_level(trigfx *t, const uint8_t e[TRIGFX_LEN], uint8_t pos, long now)
{
    unsigned mask = ((unsigned)e[1] | (unsigned)e[2] << 8) & 0x3FF;
    uint32_t packed = (uint32_t)e[3] | (uint32_t)e[4] << 8 | (uint32_t)e[5] << 16 | (uint32_t)e[6] << 24;
    int zone = pos * 10 / 256, first = 0, last = 0, i, in = 0, past = 0;
    int arrived = t->held && memcmp(t->fx, e, TRIGFX_LEN) != 0;    /* the effect changed under a held trigger */
    float force = 0, v = 0;

    for (i = 9; i >= 0; i--) if (mask >> i & 1) first = i;
    for (i = 0; i < 10; i++) if (mask >> i & 1) last = i;
    if (pos >= REST) switch (e[0]) {
    case 0x21:                                          /* feedback: a force per zone */
        in = mask >> zone & 1;
        force = (float)((packed >> (3 * zone) & 7) + 1) / 8;
        break;
    case 0x22: case 0x25:                               /* slope; weapon: gives way past the last zone */
        in = mask && zone >= first && zone < last;
        past = mask && zone >= last;
        force = (float)((e[3] & 7) + 1) / 8;
        break;
    case 0x01:                                          /* raw: start, force */
        in = pos >= e[1] && e[2];
        force = (float)e[2] / 255;
        break;
    case 0x02:                                          /* raw: start, end */
        in = pos >= e[1] && pos <= e[2];
        past = pos > e[2];
        force = 0.6f;
        break;
    case 0x26:                                          /* vibration: strength per zone, frequency */
        if (mask >> zone & 1) v = beat((float)((packed >> (3 * zone) & 7) + 1) / 8, e[9], now);
        break;
    case 0x06:                                          /* raw: frequency, strength, start */
        if (pos >= e[3] && e[2]) v = beat((float)e[2] / 255, e[1], now);
        break;
    case 0x23:                                          /* gallop: frequency */
        if (mask && zone >= first && zone <= last) v = beat(0.6f, e[4], now);
        break;
    case 0x27: {                                        /* machine: two strengths, frequency */
        unsigned a = e[3] & 7, b = e[3] >> 3 & 7;
        if (mask && zone >= first && zone <= last) v = beat((float)(a > b ? a : b) / 7, e[4], now);
        break;
    }
    }
    /* It breaks: a shot. The zone itself may never be seen: a digital trigger, or a pull faster than the reports. */
    if (past && !t->past && (t->in || !arrived)) tick(t, now, 40, 0.5f + 0.5f * force);
    else if (in && !t->in && !t->past) tick(t, now, 25, 0.25f + 0.35f * force); /* it is met */
    t->in = in;
    t->past = past;
    t->held = pos >= REST;
    memcpy(t->fx, e, TRIGFX_LEN);
    if (now < t->tick_until && t->tick > v) v = t->tick;
    return v;
}

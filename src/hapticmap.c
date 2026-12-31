/* The part of haptics.h that needs no console. */
#include "haptics.h"

#include <string.h>

static float root(float v) { return v > 0 ? __builtin_sqrtf(v) : 0; }

/* Four device ids, then 32 floats for each: 16 samples, one value more, zeros. That and the ids
 * tell a haptic ring from the others. */
static int is_block(const uint8_t *p, uint32_t ids[4])
{
    static const uint8_t zero[15 * 4];
    int k, any = 0;

    memcpy(ids, p, 16);
    for (k = 0; k < 4; k++) {
        const uint8_t *q = p + 16 + k * 128;
        float s[HAPTICS_N];
        int i;
        if (ids[k] == 0xFFFFFFFFu) continue;
        if (!ids[k] || ids[k] >= 0x01000000u || memcmp(q + 17 * 4, zero, sizeof zero) != 0) return 0;
        memcpy(s, q, sizeof s);
        for (i = 0; i < HAPTICS_N; i++)
            if (!(s[i] > -8.0f && s[i] < 8.0f)) return 0;
        any = 1;
    }
    return any;
}

int haptics_blocks(const uint8_t *tail, int len, float *out, int max, int *lane, uint32_t ids[4])
{
    int at = len - HAPTICS_BLOCK, n = 0, i;
    uint32_t id[4];

    /* The newest block ends at the write position. */
    for (; at >= 0 && n < max && is_block(tail + at, id); at -= HAPTICS_BLOCK) {
        if (!n) {
            memcpy(ids, id, sizeof id);
            for (i = 0; *lane < 0 && i < 4; i++)
                if (id[i] != 0xFFFFFFFFu) *lane = i;
        }
        if (id[*lane] != ids[*lane]) break;
        memcpy(out + (max - 1 - n) * HAPTICS_N, tail + at + 16 + *lane * 128, HAPTICS_N * sizeof *out);
        n++;
    }
    if (!n) return -1;
    for (i = 0; i < n * HAPTICS_N; i++) out[i] = out[(max - n) * HAPTICS_N + i];
    return n;
}

#define RATE 6000.0f
#define STEP 0.092f             /* radians a sample at the usual ~90 Hz */

void haptics_feed(haptics_env *e, const float s[HAPTICS_N])
{
    /* The block as a parabola a + b*x + c*x2, x = -7.5..7.5; what it misses is texture. */
    float m = 0, b = 0, c = 0, body = 0, rest = 0;
    int i;

    for (i = 0; i < HAPTICS_N; i++) m += s[i] / HAPTICS_N;
    for (i = 0; i < HAPTICS_N; i++) {
        float x = (float)i - 7.5f, x2 = x * x - 21.25f;
        b += s[i] * x / 340.0f;
        c += s[i] * x2 / 5712.0f;
    }
    for (i = 0; i < HAPTICS_N; i++) {
        float x = (float)i - 7.5f, fit = m + b * x + c * (x * x - 21.25f), d = (b + 2 * c * x) / STEP;
        float sq = fit * fit + d * d;         /* the swing's full height, wherever in it the block falls */
        body += sq / HAPTICS_N;
        rest += (s[i] - fit) * (s[i] - fit) / HAPTICS_N;
    }
    {
        float x2 = 0, d2 = 0;
        for (i = 0; i < HAPTICS_N; i++) x2 += s[i] * s[i] / HAPTICS_N;
        for (i = 1; i < HAPTICS_N; i++) d2 += (s[i] - s[i - 1]) * (s[i] - s[i - 1]) / (HAPTICS_N - 1);
        e->x2 += 0.25f * (x2 - e->x2);
        e->d2 += 0.25f * (d2 - e->d2);
    }
    body = root(body);
    rest = 1.41f * root(rest);
    e->body = body > e->body ? body : e->body + 0.35f * (body - e->body);
    e->rough = rest > e->rough ? rest : e->rough + 0.45f * (rest - e->rough);
    e->slow += 0.06f * (e->body - e->slow);
    e->peak = e->body > e->peak ? e->body : e->peak * 0.96f;    /* halves in 90 ms */
}

float haptics_pitch(const haptics_env *e)
{
    return e->x2 > 1e-7f ? root(e->d2 / e->x2) * RATE / 6.2832f : 0;
}

/* The small motor's share of the force: none up to 70 Hz, most from 190 Hz.
 * Never all: a sharp hit still needs the large one's weight. */
static float small_share(float hz)
{
    float k = (hz - 70.0f) / 120.0f;
    return k < 0 ? 0 : 0.8f * (k > 1 ? 1 : k * k * (3 - 2 * k));
}

/* A motor's force grows with the square of its speed, the DualSense's with the signal; and its soft
 * effects are felt far better than a slow motor's, so those are lifted, by up to a third. */
static float speed_for(float a, const haptics_tune *t)
{
    float v = root(a * 1.2f * (float)t->gain / 100.0f);
    v = v * (1.35f - 0.35f * v);
    return v > 1 ? 1 : v;
}

static uint8_t motor(haptics_motor *m, float want, float up, float down, float dt, int min, const haptics_tune *t)
{
    float tau = want > m->speed ? up : down, u;

    if (dt < 1) dt = 1;
    if (dt > 30) dt = 30;
    /* The drive that would bring it to that speed by the next time: more than asked at first, none
     * at all while it is still too fast. */
    u = m->speed + (want - m->speed) * tau / dt;
    u = want + (u - want) * (float)t->punch / 100.0f;
    /* Cut the power for a real end only, not for every ripple of a soft effect. */
    if (want > 0.75f * m->speed && u < 0.6f * want) u = 0.6f * want;
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    if (want <= 0) u = 0;
    m->speed += (u - m->speed) * (dt / (tau + dt));
    if (u < 0.02f) return 0;
    return (uint8_t)((float)min + (255.0f - (float)min) * u + 0.5f);
}

/* Soft texture: taps of 8 ms at full drive, too short to spin the motor up, each a small kick;
 * the stronger and the higher the effect, the closer together. 1 during a tap, else 0. */
static float taps(haptics_env *e, float a, float dt)
{
    float every, hz = haptics_pitch(e);

    e->tap_left -= dt;
    e->tap_wait -= dt;
    if (e->tap_left > 0) return 1;
    if (a <= 0) return 0;
    every = 2500.0f / (hz < 60 ? 60 : hz > 250 ? 250 : hz);         /* 42 to 10 ms */
    every *= 1.6f - 6.0f * (a > 0.1f ? 0.1f : a);                   /* wider when faint */
    if (every < 20) every = 20;
    if (e->tap_wait > 0) return 0;
    e->tap_left = 8;
    e->tap_wait = every;
    return 1;
}

void haptics_drive(haptics_env *e, const haptics_tune *t, float dt, int live, float trig_l,
                   float trig_r, uint8_t *large, uint8_t *small)
{
    float gate = (float)t->gate / 1000.0f, l = 0, s = 0, hit = e->body - 1.5f * e->slow;

    if (e->body < 0.2f * e->peak) live = 0;     /* the tail of a hit: let it end */

    if (live) {
        float a = e->body - gate * 0.5f, k = small_share(haptics_pitch(e)) * (float)t->pitch / 100.0f, dip;
        /* A motor blurs quick beats together: what lies under the last beat is pushed further down. */
        dip = e->peak > 0 ? e->body / e->peak : 1;
        a *= 1 - (float)t->pulse / 100.0f * (1 - dip);
        if (e->body > gate) {
            l = speed_for(a * (1 - k), t);
            s = speed_for(a * k, t);
        }
        if (e->rough * 2 > gate && speed_for(e->rough * 2, t) > s) s = speed_for(e->rough * 2, t);
        if (hit > gate && speed_for(hit * 0.6f, t) > s) s = speed_for(hit * 0.6f, t);   /* the edge of a hit */
        s *= (float)t->texture / 100.0f;
        if (s > 1) s = 1;
    }
    /* The 3C+ repeats its grips in its triggers: L2 goes to the left (large) motor, R2 to the right. */
    trig_l *= (float)t->triggers / 100.0f;
    trig_r *= (float)t->triggers / 100.0f;
    if (trig_l > l) l = trig_l > 1 ? 1 : trig_l;
    if (trig_r > s) s = trig_r > 1 ? 1 : trig_r;
    *large = motor(&e->large, l, 45, 70, dt, t->min_large, t);
    *small = motor(&e->small, s, 25, 40, dt, t->min_small, t);
    if (live && t->grain && e->body > gate && e->peak < 0.12f && trig_r <= 0 && hit <= gate) {
        float v = 110 + 1.4f * (float)t->grain * (0.3f + 7 * e->body);
        *small = taps(e, e->body, dt) > 0 ? (uint8_t)(v > 255 ? 255 : v) : 0;
    } else {
        e->tap_left = 0;
    }
}

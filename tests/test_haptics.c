/* The haptic ring's blocks and what the motors make of them. Runs on the PC.
 * With files named: ring dumps ("<file> 1" must decode, "<file> 0" must not). */
#include "haptics.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static void block(uint8_t *p, float a, int half)
{
    float s[17];
    int i;
    memset(p, 0, HAPTICS_BLOCK);
    p[0] = 0x0d; p[1] = 3; p[2] = 0x0b;
    memset(p + 4, 255, 12);
    for (i = 0; i < 17; i++) s[i] = (i / half) % 2 ? -a : a;
    memcpy(p + 16, s, sizeof s);
}

int main(int argc, char **argv)
{
    static uint8_t b[HAPTICS_TAIL], f[HAPTICS_RING];
    float s[6 * HAPTICS_N];
    haptics_env e;
    const haptics_tune t = HAPTICS_TUNE_DEFAULT;
    uint8_t l, h;
    int lane = -1;
    uint32_t ids[4];
    int i;

    memset(&e, 0, sizeof e);
    for (i = 0; i < 6; i++) block(b + i * HAPTICS_BLOCK, 0.1f * (float)(i + 1), 8);
    CHECK(haptics_blocks(b, sizeof b, s, 6, &lane, ids) == 6 && s[0] > 0.09f && s[0] < 0.11f && s[80] > 0.59f, "six blocks, oldest first");
    CHECK(haptics_blocks(b, sizeof b, s, 2, &lane, ids) == 2 && s[0] > 0.49f && s[0] < 0.51f, "only the newest two");
    CHECK(haptics_blocks(b, HAPTICS_BLOCK - 4, s, 6, &lane, ids) == -1, "too short");
    {   /* a second controller beside the first */
        uint32_t id = 0x10030d;
        float v = 0.25f;
        memcpy(b + 5 * HAPTICS_BLOCK + 4, &id, 4);
        memcpy(b + 5 * HAPTICS_BLOCK + 16 + 128, &v, 4);
        lane = 1;
        CHECK(haptics_blocks(b, sizeof b, s, 6, &lane, ids) == 1 && s[0] == v && ids[0] == 0x0b030d && ids[1] == id, "the second pad's own");
        lane = 0;
        CHECK(haptics_blocks(b, sizeof b, s, 6, &lane, ids) == 6, "the first is undisturbed");
    }
    b[sizeof b - HAPTICS_BLOCK + 16 + 127] = 1;
    CHECK(haptics_blocks(b, sizeof b, s, 6, &lane, ids) == -1, "samples where zeros belong: another ring");
    memset(b, 0, sizeof b);
    CHECK(haptics_blocks(b, sizeof b, s, 6, &lane, ids) == -1, "no header");

    haptics_drive(&e, &t, 8, 1, 0, 0, &l, &h);
    CHECK(!l && !h, "silence");
    block(b, 0.35f, 8);                 /* 375 Hz: a sharp hit */
    haptics_blocks(b, HAPTICS_BLOCK, s, 1, &lane, ids);
    haptics_feed(&e, s);
    haptics_drive(&e, &t, 4, 1, 0, 0, &l, &h);
    CHECK(h > 200 && l > 200, "a sharp hit drives both hard at once (%d %d)", l, h);
    memset(&e, 0, sizeof e);
    for (i = 0; i < HAPTICS_N; i++) s[i] = 0.35f * sinf(0.0942f * (float)i);
    haptics_feed(&e, s);                /* 90 Hz: a heavy one */
    haptics_drive(&e, &t, 4, 1, 0, 0, &l, &h);
    CHECK(l > 200, "a heavy hit drives the large motor hard at once (%d)", l);
    memset(s, 0, sizeof s);
    for (i = 0; i < 6; i++) { haptics_feed(&e, s); haptics_drive(&e, &t, 5.33f, 1, 0, 0, &l, &h); }
    CHECK(!l && !h, "power off within 32 ms (%d %d)", l, h);
    for (i = 0; i < HAPTICS_N; i++) s[i] = 0.002f;
    memset(&e, 0, sizeof e);
    for (i = 0; i < 40; i++) { haptics_feed(&e, s); haptics_drive(&e, &t, 5.33f, 1, 0, 0, &l, &h); }
    CHECK(!l && !h, "a hum under the gate is left out");
    for (i = 0; i < HAPTICS_N; i++) s[i] = 0.3f;
    haptics_feed(&e, s);
    haptics_drive(&e, &t, 8, 0, 0, 0, &l, &h);
    CHECK(!l && !h, "no signal: off, whatever was left");

    {   /* a soft effect is never left out, and is taps, not a steady hum */
        int k, on = 0, edges = 0, was = 0;
        memset(&e, 0, sizeof e);
        for (k = 0; k < 300; k++) {
            for (i = 0; i < HAPTICS_N; i++) s[i] = 0.03f * sinf(1.2f * (float)(k * 32 + i) * 0.15f);
            haptics_feed(&e, s);
            haptics_drive(&e, &t, 5.33f, 1, 0, 0, &l, &h);
            on += h > 0;
            edges += h && !was;
            was = h;
        }
        CHECK(on > 60 && on < 240 && edges > 30, "soft texture: on %d of 300, %d taps", on, edges);
    }
    {   /* its taps grow with the effect up to the motor's maximum, never past it and round to almost nothing */
        int k, a, weakest = 255;
        for (a = 60; a < 120; a++) {
            memset(&e, 0, sizeof e);
            for (k = 0; k < 60; k++) {
                for (i = 0; i < HAPTICS_N; i++) s[i] = 0.001f * (float)a * sinf(0.0942f * (float)(k * 32 + i));
                haptics_feed(&e, s);
                haptics_drive(&e, &t, 5.33f, 1, 0, 0, &l, &h);
                if (k > 30 && e.tap_left == 8 && h < weakest) weakest = h;      /* a tap just begun */
            }
        }
        CHECK(weakest > 110, "a strong soft texture's weakest tap: %d", weakest);
    }
    {   /* pitch: a low wave turns the large motor, a high one the small */
        int hz, k;
        for (hz = 40; hz <= 320; hz *= 2) {
            float got;
            memset(&e, 0, sizeof e);
            for (k = 0; k < 60; k++) {
                for (i = 0; i < HAPTICS_N; i++) s[i] = 0.3f * sinf(6.28319f * (float)hz * (float)(k * 32 + i) / 6000.0f);
                haptics_feed(&e, s);
                haptics_drive(&e, &t, 5.33f, 1, 0, 0, &l, &h);
            }
            got = haptics_pitch(&e);
            CHECK(got > (float)hz * 0.7f && got < (float)hz * 1.4f, "%d Hz heard as %.0f", hz, (double)got);
            CHECK(hz > 60 || l > h, "%d Hz: large %d small %d", hz, l, h);
            CHECK(hz < 200 || h > l, "%d Hz: large %d small %d", hz, l, h);
        }
    }

    for (i = 1; i + 1 < argc; i += 2) {
        FILE *in = fopen(argv[i], "rb");
        int want = atoi(argv[i + 1]), ticks = 0, good = 0, loud = 0, max = 0;
        memset(&e, 0, sizeof e);
        while (in && fread(f, 1, sizeof f, in) == sizeof f) {
            uint32_t wp;
            int len, n;
            memcpy(&wp, f + 4, 4);
            len = wp - 16 < HAPTICS_TAIL ? (int)wp - 16 : HAPTICS_TAIL;
            if (len < HAPTICS_BLOCK) continue;
            ticks++;
            n = haptics_blocks(f + wp - len, len, s, 6, &lane, ids);
            if (n < 0) continue;
            good++;
            { int k; for (k = 0; k < n; k++) haptics_feed(&e, s + k * HAPTICS_N); }
            haptics_drive(&e, &t, 30, 1, 0, 0, &l, &h);
            if (l || h) loud++;
            if (l > max) max = l;
        }
        if (in) fclose(in);
        printf("%s: %d of %d decoded, motors on in %d, large max %d\n", argv[i], good, ticks, loud, max);
        CHECK(in && ticks && (want ? good == ticks : good == 0), "%s", argv[i]);
    }
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}

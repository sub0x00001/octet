/* Following the haptic rings of a pretend orbis_audiod: which ring a pad is felt from, and how often they
 * are searched for. Runs on the PC, with the console's headers from tests/ps5stub. */
#include "haptics.h"
#include "log.h"

#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/user.h>

#define BASE 0x10000000ull
#define NONE 0xFFFFFFFFu
#define MAX_RINGS 8

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint8_t mem[MAX_RINGS][HAPTICS_RING];
static int n_rings, looks;

uint64_t kernel_get_ucred_authid(pid_t p) { (void)p; return 1; }
int kernel_set_ucred_authid(pid_t p, uint64_t id) { (void)p; (void)id; return 0; }
int kernel_get_ucred_caps(pid_t p, uint8_t c[16]) { (void)p; memset(c, 0, 16); return 0; }
int kernel_set_ucred_caps(pid_t p, const uint8_t c[16]) { (void)p; (void)c; return 0; }
void log_line(const char *fmt, ...) { (void)fmt; }
long now_ms(void) { return 0; }

int mdbg_copyout(pid_t pid, intptr_t from, void *to, size_t n)
{
    uint64_t at = (uint64_t)from - BASE;
    (void)pid;
    if (at / HAPTICS_RING >= (uint64_t)n_rings || at % HAPTICS_RING + n > HAPTICS_RING) return -1;
    memcpy(to, mem[at / HAPTICS_RING] + at % HAPTICS_RING, n);
    return 0;
}

int sysctl(const int *mib, unsigned k, void *out, size_t *len, const void *in, size_t in_len)
{
    (void)k; (void)in; (void)in_len;
    if (mib[2] == KERN_PROC_VMMAP) {
        struct kinfo_vmentry e[MAX_RINGS];
        int i;
        for (i = 0; i < n_rings; i++)
            e[i] = (struct kinfo_vmentry){ sizeof e[0], KVME_PROT_READ, BASE + (uint64_t)i * HAPTICS_RING, BASE + (uint64_t)(i + 1) * HAPTICS_RING };
        if (out) { memcpy(out, e, (size_t)n_rings * sizeof e[0]); looks++; }
        *len = (size_t)n_rings * sizeof e[0];
    } else {
        uint8_t p[1024] = { 0 };
        int size = sizeof p;
        pid_t pid = 77;
        memcpy(p, &size, 4);
        memcpy(p + 72, &pid, 4);
        memcpy(p + 447, "orbis_audiod", 13);
        if (out) memcpy(out, p, sizeof p);
        *len = sizeof p;
    }
    return 0;
}

/* One more block in ring r: a strong beat for every id in it. */
static void play(int r, const uint32_t ids[4])
{
    uint8_t *m = mem[r];
    uint32_t h[2], i, k;
    memcpy(h, m, 8);
    if (!h[0]) { h[0] = HAPTICS_RING; h[1] = 16; }
    if (h[1] + HAPTICS_BLOCK > HAPTICS_RING) h[1] = 16;
    memset(m + h[1], 0, HAPTICS_BLOCK);
    memcpy(m + h[1], ids, 16);
    for (k = 0; k < 4; k++)
        for (i = 0; ids[k] != NONE && i < HAPTICS_N; i++) {
            float v = i < 8 ? 0.5f : -0.5f;
            memcpy(m + h[1] + 16 + k * 128 + i * 4, &v, 4);
        }
    h[1] += HAPTICS_BLOCK;
    memcpy(m, h, 8);
}

static void start(int rings)
{
    char out[4096];
    memset(mem, 0, sizeof mem);
    n_rings = rings;
    looks = 0;
    haptics_web("POST", "/api/haptics?on=1", out, sizeof out);
}

int main(void)
{
    static long now = 1000000;          /* goes on from test to test, as the console's does */
    const uint32_t pad[4] = { 0x0b030d, NONE, NONE, NONE };
    uint8_t l, s;
    int i, quiet;

    haptics_load("/dev/null");

    /* the same pad in two rings, the old one last in the list and no longer written */
    start(2);
    play(0, pad); play(1, pad);
    for (i = quiet = 0; i < 4000; i++, now += 5) {      /* 20 s */
        play(0, pad);
        haptics_poll(now, 1);
        haptics_get(now, 0, pad[0], 0, 0, &l, &s);
        quiet += i > 10 && !l && !s;
    }
    CHECK(!quiet, "a stale ring beside the live one: still for %d of 4000 reads", quiet);
    CHECK(looks < 4, "a stale ring beside the live one: %d searches in 20 s", looks);

    /* more ids than there used to be room for: an old ring with two, the live one with three others */
    {
        const uint32_t old[4] = { 0x01030d, 0x02030d, NONE, NONE }, three[4] = { 0x03030d, 0x04030d, 0x05030d, NONE };
        now += 20000;
        start(2);
        play(0, old); play(1, three);
        for (i = quiet = 0; i < 4000; i++, now += 5) {
            play(1, three);
            haptics_poll(now, 1);
            haptics_get(now, 0, three[2], 0, 0, &l, &s);
            quiet += i > 700 && !l && !s;               /* the search may wait up to 3 s */
        }
        CHECK(!quiet, "five ids: the last is still for %d reads", quiet);
        CHECK(looks < 9, "five ids: %d searches in 20 s", looks);
    }

    /* far more ids than any table holds: never faster than every 3 s, and the known ones go on */
    {
        uint32_t ids[4];
        int r;
        now += 20000;
        start(MAX_RINGS);
        for (i = quiet = 0; i < 4000; i++, now += 5) {
            for (r = 0; r < MAX_RINGS; r++) {
                int k;
                for (k = 0; k < 4; k++) ids[k] = 0x100u * (uint32_t)(r * 4 + k + 1);
                play(r, ids);
            }
            haptics_poll(now, 1);
            haptics_get(now, 0, 0x100, 0, 0, &l, &s);
            quiet += i > 700 && !l && !s;
        }
        CHECK(looks < 9, "too many ids: %d searches in 20 s", looks);
        CHECK(!quiet, "too many ids: the first is still for %d reads", quiet);
    }

    /* the pad's ring is replaced by a new one: found within the 5 s it takes to give up the old, and the search */
    now += 20000;
    start(1);
    play(0, pad);
    for (i = 0; i < 200; i++, now += 5) { play(0, pad); haptics_poll(now, 1); }
    n_rings = 2;
    for (i = 0; i < 1800; i++, now += 5) { play(1, pad); haptics_poll(now, 1); }
    haptics_get(now, 0, pad[0], 0, 0, &l, &s);
    CHECK(l || s, "a new ring for the pad is found");

    /* a second pad joins the ring */
    now += 20000;
    start(1);
    for (i = 0; i < 2000; i++, now += 5) { play(0, pad); haptics_poll(now, 1); }
    {
        const uint32_t two[4] = { 0x0b030d, 0x10030d, NONE, NONE };
        for (i = 0; i < 20; i++, now += 5) { play(0, two); haptics_poll(now, 1); }
        haptics_get(now, 1, two[1], 0, 0, &l, &s);
        CHECK(l || s, "a pad that joined is felt at once");
    }

    /* nothing is written any more: still, and no search after search */
    haptics_get(now + 600, 0, pad[0], 0, 0, &l, &s);
    haptics_get(now + 630, 0, pad[0], 0, 0, &l, &s);
    CHECK(!l && !s, "no signal: off");
    looks = 0;
    for (i = 0; i < 4000; i++, now += 5) haptics_poll(now, 1);
    CHECK(looks < 9, "no signal: %d searches in 20 s", looks);

    printf("%s (%d failure(s))\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}

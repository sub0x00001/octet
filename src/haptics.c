/* Reading the haptic ring of orbis_audiod (haptics.h). Read-only. */
#include "haptics.h"
#include "host.h"
#include "log.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>

#define T_READ    4             /* ms between reads */
#define T_LOOK    3000          /* ms between looks for the rings */
#define T_QUIET   500           /* ms without new samples: only the triggers are felt */
#define T_STALE   60            /* ms without new samples: silence, whatever the envelope says */
#define T_GONE    5000          /* ms without new samples: the ring is given up */
#define N_RING    16            /* pads in rings: four in each */

typedef struct {
    uint64_t base;
    uint32_t wp;
    long fresh_at;
    int lane;
    uint32_t device;
    haptics_env env;
} ring;

static ring g_ring[N_RING];
static int g_n, g_again, g_on, g_said = -1;    /* g_again: a pad may be missing here, look when it is time */
static haptics_tune g_tune = HAPTICS_TUNE_DEFAULT;
int haptics_rate = 4;
static char g_path[128];
static haptics_env g_play[HOST_MAX_PADS];       /* a pattern from the page, felt as if a game sent it */
static haptics_env g_still[HOST_MAX_PADS];      /* no game signal: the triggers alone */
static int g_pattern;
static long g_play_at, g_play_block[HOST_MAX_PADS], g_drive_at[HOST_MAX_PADS];
static pid_t g_pid = -1;
static long g_read_at, g_look_at = -T_LOOK;

static pid_t find_audiod(void)
{
    int mib[4] = { CTL_KERN, KERN_PROC, 8 /* KERN_PROC_PROC */, 0 };
    size_t n = 0;
    uint8_t *b, *p;
    pid_t r = -1;

    if (sysctl(mib, 4, NULL, &n, NULL, 0) != 0 || !n) return -1;
    n += 4096;
    if (!(b = malloc(n))) return -1;
    if (sysctl(mib, 4, b, &n, NULL, 0) == 0)
        for (p = b; p + 512 < b + n;) {
            int s = *(int *)p;
            if (s < 512 || p + s > b + n) break;
            if (!strncmp((char *)p + 447, "orbis_audiod", 12)) r = *(pid_t *)(p + 72);
            p += s;
        }
    free(b);
    return r;
}

/* The bytes that end at the ring's write position. Their count, 0 when just wrapped, -1 on error. */
static int read_tail(uint64_t base, uint32_t *wp, uint8_t *buf)
{
    uint32_t h[4];
    int len;

    if (mdbg_copyout(g_pid, (intptr_t)base, h, sizeof h) != 0) return -1;
    if (h[0] != HAPTICS_RING || h[1] > HAPTICS_RING || h[1] < 16) return -1;
    len = h[1] - 16 < HAPTICS_TAIL ? (int)(h[1] - 16) : HAPTICS_TAIL;
    if (*wp == h[1]) return 0;
    *wp = h[1];
    if (len < HAPTICS_BLOCK) return 0;
    return mdbg_copyout(g_pid, (intptr_t)(base + h[1] - (uint32_t)len), buf, (size_t)len) == 0 ? len : -1;
}

/* The pad's ring that was written last: an old one can still be there beside it. -1 if none. */
static int ring_of(uint32_t device)
{
    int i, best = -1;
    for (i = 0; i < g_n; i++)
        if (g_ring[i].device == device && (best < 0 || g_ring[i].fresh_at > g_ring[best].fresh_at)) best = i;
    return best;
}

/* The rings there are now. One already followed goes on as it was; a new one counts once it is written. */
static void look(long now)
{
    static ring was[N_RING];
    int n_was = g_n, j;
    static const uint8_t all[16] = { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 };
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, 0 };
    uint8_t caps[16], *b = NULL, *p, tail[HAPTICS_TAIL];
    pid_t me = getpid();
    uint64_t authid = kernel_get_ucred_authid(me);
    float s[6 * HAPTICS_N];
    size_t n = 0;

    if (!authid || kernel_get_ucred_caps(me, caps) != 0) return;
    kernel_set_ucred_authid(me, 0x4800000000010003ULL);
    kernel_set_ucred_caps(me, all);
    g_pid = find_audiod();
    mib[3] = g_pid;
    if (g_pid > 0 && sysctl(mib, 4, NULL, &n, NULL, 0) == 0 && n) {
        n = n * 2 + 16384;
        if ((b = malloc(n)) && sysctl(mib, 4, b, &n, NULL, 0) != 0) { free(b); b = NULL; }
    }
    kernel_set_ucred_authid(me, authid);
    kernel_set_ucred_caps(me, caps);
    memcpy(was, g_ring, sizeof was);
    g_n = 0;
    if (b)
        for (p = b; p + 16 <= b + n && g_n < N_RING;) {
            struct kinfo_vmentry *k = (struct kinfo_vmentry *)p;
            if (k->kve_structsize <= 0) break;
            if (k->kve_end - k->kve_start == HAPTICS_RING && (k->kve_protection & KVME_PROT_READ)) {
                uint32_t wp = 0, ids[4];
                int lane, len = read_tail(k->kve_start, &wp, tail);
                for (lane = 0; len > 0 && lane < 4 && g_n < N_RING; lane++) {
                    if (haptics_blocks(tail, len, s, 1, &lane, ids) < 1) break;
                    if (ids[lane] == 0xFFFFFFFFu) continue;
                    for (j = 0; j < n_was; j++)
                        if (was[j].base == k->kve_start && was[j].lane == lane && was[j].device == ids[lane]) break;
                    if (j < n_was) { g_ring[g_n++] = was[j]; continue; }
                    memset(&g_ring[g_n], 0, sizeof g_ring[g_n]);
                    g_ring[g_n].device = ids[lane];
                    g_ring[g_n].lane = lane;
                    g_ring[g_n].base = k->kve_start;
                    g_ring[g_n].wp = wp;
                    g_ring[g_n++].fresh_at = now - T_QUIET - 1;
                }
            }
            p += k->kve_structsize;
        }
    free(b);
    if (g_n != g_said) {
        g_said = g_n;
        log_line("haptics: %d ring(s) in orbis_audiod (pid %d)%s", g_n, (int)g_pid,
                 g_n ? "" : ": no rumble in PS5 games for now");
    }
}

void haptics_poll(long now, int wanted)
{
    uint8_t tail[HAPTICS_TAIL];
    float s[6 * HAPTICS_N];
    int i;

    if (!g_on || !wanted) return;
    if ((!g_n || g_again) && now - g_look_at >= T_LOOK) {
        g_look_at = now;
        g_again = 0;
        look(now);
        return;
    }
    if (now - g_read_at < T_READ) return;
    for (i = 0; i < g_n; i++) {
        ring *r = &g_ring[i];
        uint32_t was = r->wp, ids[4];
        int len = read_tail(r->base, &r->wp, tail), n, n0, fresh;
        if (len < 0 || now - r->fresh_at > T_GONE) {    /* gone, or no longer written: this one only */
            uint32_t device = r->device;
            g_ring[i--] = g_ring[--g_n];
            g_again |= ring_of(device) < 0;             /* the pad may be in a new one */
            continue;
        }
        if (!len) continue;
        fresh = r->wp > was ? (int)((r->wp - was + HAPTICS_BLOCK - 1) / HAPTICS_BLOCK) : 2;
        if (fresh > 6) fresh = 6;
        n = haptics_blocks(tail, len, s, fresh, &r->lane, ids);
        if (n < 0) continue;
        for (n0 = 0; n0 < 4; n0++) {                    /* a pad that joined since: look again */
            int j, known = ids[n0] == 0xFFFFFFFFu;
            for (j = 0; j < g_n; j++) known |= g_ring[j].device == ids[n0];
            g_again |= !known;
        }
        if (ids[r->lane] != r->device) continue;
        {
            int k;
            for (k = 0; k < n; k++) haptics_feed(&r->env, s + k * HAPTICS_N);
        }
        r->fresh_at = now;
    }
    g_read_at = now;
}

/* The page's patterns, as swing over time (ms): 1 taps, 2 a hit, 3 light texture, 4 a slow swell. */
static float pattern(int p, long t)
{
    switch (p) {
    case 1: return t < 1200 && t % 300 < 25 ? 0.35f : 0;
    case 2: return t < 25 ? 0.9f : t < 350 ? 0.5f * (float)(350 - t) / 325.0f : 0;
    case 3: return t < 1500 && t % 60 < 20 ? 0.06f : 0;
    case 4: return t < 1500 ? 0.4f * (float)t / 1500.0f : t < 3000 ? 0.4f * (float)(3000 - t) / 1500.0f : 0;
    }
    return 0;
}

void haptics_get(long now, int slot, uint32_t device, float trig_l, float trig_r, uint8_t *large, uint8_t *small)
{
    static const haptics_env none;
    float dt = (float)(now - g_drive_at[slot]);
    int i, best;

    g_drive_at[slot] = now;
    *large = *small = 0;
    if (g_pattern) {
        long t = now - g_play_at;
        if (t > 3200) { g_pattern = 0; return; }
        if (g_pattern == 5) { if (t < 1200) *large = (uint8_t)g_tune.min_large; return; }
        if (g_pattern == 6) { if (t < 1200) *small = (uint8_t)g_tune.min_small; return; }
        for (; g_play_block[slot] * 16 / 3 <= t; g_play_block[slot]++) {
            float s[HAPTICS_N], a = pattern(g_pattern, g_play_block[slot] * 16 / 3);
            for (i = 0; i < HAPTICS_N; i++) {
                /* a parabola wave: close to a sine, with none to link; 90 Hz, 250 for the light texture */
                int half = g_pattern == 3 ? 15 : 33;
                long k = (g_play_block[slot] * 32 + i) % (2 * half);
                float x = (float)(k % half) / (float)half;
                s[i] = a * 4 * x * (1 - x) * (k < half ? 1.0f : -1.0f);
            }
            haptics_feed(&g_play[slot], s);
        }
        haptics_drive(&g_play[slot], &g_tune, dt, 1, 0, 0, large, small);
        return;
    }
    if (!g_on) return;
    best = ring_of(device);
    if (best < 0 || now - g_ring[best].fresh_at > T_QUIET) {
        if (best >= 0) g_ring[best].env = none;
        haptics_drive(&g_still[slot], &g_tune, dt, 0, trig_l, trig_r, large, small);
        return;
    }
    haptics_drive(&g_ring[best].env, &g_tune, dt, now - g_ring[best].fresh_at <= T_STALE, trig_l, trig_r, large, small);
}

static const struct { const char *key; int *v, lo, hi; } KEYS[] = {
    { "on=", &g_on, 0, 1 }, { "gain=", &g_tune.gain, 10, 400 }, { "gate=", &g_tune.gate, 0, 200 },
    { "punch=", &g_tune.punch, 0, 100 }, { "texture=", &g_tune.texture, 0, 200 },
    { "pitch=", &g_tune.pitch, 0, 100 }, { "pulse=", &g_tune.pulse, 0, 100 },
    { "rate=", &haptics_rate, 2, 16 }, { "grain=", &g_tune.grain, 0, 100 }, { "trig=", &g_tune.triggers, 0, 200 }, { "minl=", &g_tune.min_large, 0, 150 }, { "mins=", &g_tune.min_small, 0, 150 },
};

static void take(const char *s)
{
    size_t i;
    for (i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        const char *p = strstr(s, KEYS[i].key);
        int v;
        if (!p || sscanf(p + strlen(KEYS[i].key), "%d", &v) != 1) continue;
        *KEYS[i].v = v < KEYS[i].lo ? KEYS[i].lo : v > KEYS[i].hi ? KEYS[i].hi : v;
    }
}

void haptics_load(const char *path)
{
    char b[256] = "";
    FILE *f;

    snprintf(g_path, sizeof g_path, "%s", path);
    if (!(f = fopen(path, "r"))) return;
    if (fgets(b, sizeof b, f)) take(b);
    fclose(f);
}

static void save(void)
{
    FILE *f = fopen(g_path, "w");
    size_t i;

    if (!f) { log_line("haptics: cannot save %s", g_path); return; }
    for (i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) fprintf(f, "%s%d&", KEYS[i].key, *KEYS[i].v);
    fprintf(f, "\n");
    fclose(f);
}

static const char PAGE[] =
"<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>octet rumble</title>"
"<style>body{font:16px system-ui;background:#15171c;color:#e8eaf0;max-width:34rem;margin:auto;padding:16px}"
"label{display:block;margin:14px 0 2px}small{color:#a4aabb;display:block}input{width:100%}button{font:inherit;padding:10px 14px;margin:4px 4px 4px 0;"
"background:#2b303c;color:inherit;border:1px solid #4a5163;border-radius:8px}</style><h1>Rumble tuning</h1><div id=s></div>"
"<h2>Feel it</h2><div id=b></div><p><button id=d>Defaults</button></p><p id=l></p><script>"
"const K=[['on','Rumble in PS5 games',0,1,'1 on, 0 off. Experimental: reads the haptics the console plays'],['gain','Strength',10,400,'Everything stronger or weaker'],['gate','Ignore weaker than',0,200,'Raise it if it hums when a DualSense would be still'],"
"['punch','Punch',0,100,'Sharper starts and stops'],['texture','Fine detail',0,200,'The small motor'],"
"['pitch','Pitch matching',0,100,'Low rumbles to the large motor, high buzzes to the small one'],['pulse','Separate beats',0,100,'Deeper gaps between quick beats'],['grain','Soft texture',0,100,'Tiny taps instead of a faint hum'],['trig','Trigger effects',0,200,'Adaptive triggers, felt as vibration'],['minl','Large motor start',0,150,'Raise until its test is just felt'],['mins','Small motor start',0,150,'Raise until its test is just felt']],"
"B=[['Taps',1],['Hit',2],['Light texture',3],['Swell',4],['Large motor start',5],['Small motor start',6]],$=i=>document.getElementById(i);"
"const post=q=>fetch('/api/haptics?'+q,{method:'POST'});"
"K.forEach(([k,n,a,z,h])=>{const l=document.createElement('label');l.innerHTML=n+' <b id=v_'+k+'></b><small>'+h+'</small><input type=range id='+k+' min='+a+' max='+z+'>';"
"$('s').append(l);$(k).oninput=e=>$('v_'+k).textContent=e.target.value;$(k).onchange=e=>post(k+'='+e.target.value)});"
"B.forEach(([n,p])=>{const b=document.createElement('button');b.textContent=n;b.onclick=()=>post('play='+p);$('b').append(b)});"
"const load=()=>fetch('/api/haptics').then(r=>r.json()).then(j=>{K.forEach(([k])=>{$(k).value=j[k];$('v_'+k).textContent=j[k]})});"
"$('d').onclick=()=>post('gain=100&gate=6&punch=80&texture=100&pitch=100&pulse=70&rate=4&grain=100&trig=100&minl=35&mins=35').then(load);load();"
"setInterval(()=>fetch('/api/haptics').then(r=>r.json()).then(j=>$('l').textContent='Game signal: '+(j.rings?j.body.toFixed(3):'none')),500)</script>";

int haptics_web(const char *method, const char *path, char *out, int size)
{
    if (!strcmp(method, "GET") && !strcmp(path, "/tune")) return snprintf(out, (size_t)size, "%s", PAGE);
    if (strncmp(path, "/api/haptics", 12) != 0) return 0;
    if (!strcmp(method, "POST")) {
        const char *p = strstr(path, "play=");
        if (p) {
            g_pattern = p[5] >= '1' && p[5] <= '6' ? p[5] - '0' : 0;
            memset(g_play, 0, sizeof g_play);
            memset(g_play_block, 0, sizeof g_play_block);
            g_play_at = now_ms();
        } else {
            take(path);
            save();
        }
    }
    return snprintf(out, (size_t)size, "{\"on\":%d,\"gain\":%d,\"gate\":%d,\"punch\":%d,\"texture\":%d,\"trig\":%d,\"pitch\":%d,\"pulse\":%d,\"grain\":%d,\"rate\":%d,\"minl\":%d,\"mins\":%d,"
                    "\"rings\":%d,\"body\":%.4f,\"rough\":%.4f,\"hz\":%.0f}", g_on, g_tune.gain, g_tune.gate, g_tune.punch, g_tune.texture,
                    g_tune.triggers, g_tune.pitch, g_tune.pulse, g_tune.grain, haptics_rate, g_tune.min_large, g_tune.min_small, g_n, g_n ? (double)g_ring[0].env.body : 0.0,
                    g_n ? (double)g_ring[0].env.rough : 0.0,
                    g_n ? (double)haptics_pitch(&g_ring[0].env) : 0.0);
}

/* DualSense haptics -> rumble motors, for PS5 games.
 *
 * A PS5 game's vibration is an audio signal the virtual DualSense never sees.
 * The audio daemon (orbis_audiod) writes it to a ring in its own memory, 16
 * float samples every 5.33 ms (about the first half of each such slice, at
 * 6 kHz); octet only ever reads that memory. Off until the page turns it on.
 * The idea is from cemitoc's OmniPad-CE fork (GPL-3.0); the ring and its
 * layout were found on FW 14.40. Where nothing matches, it stays silent. */
#ifndef OCTET_HAPTICS_H
#define OCTET_HAPTICS_H

#include <stdint.h>

#define HAPTICS_RING   0x20000          /* bytes; also the ring's first word, the second is the write position */
#define HAPTICS_BLOCK  528              /* four device ids, then 32 floats for each */
#define HAPTICS_N      16               /* of which the first 16 are samples */
#define HAPTICS_TAIL   (6 * HAPTICS_BLOCK)

/* What the page can tune. Percent, except gate and the two starting levels. */
typedef struct {
    int gain;                   /* strength of everything */
    int gate;                   /* effects weaker than this (thousandths) are left out */
    int punch;                  /* how far the motors are driven ahead of their inertia */
    int texture;                /* the small motor's share of fine, fast effects */
    int pitch;                  /* how far the signal's pitch chooses the motor: low large, high small */
    int pulse;                  /* how deep the dips between beats are cut */
    int grain;                  /* soft effects as quick taps of the small motor, not a hum */
    int triggers;               /* adaptive-trigger effects */
    int min_large, min_small;   /* 0..255: where each motor just begins to turn */
} haptics_tune;

#define HAPTICS_TUNE_DEFAULT { 100, 6, 80, 100, 100, 70, 100, 100, 35, 35 }

/* One motor, as octet believes it turns: speed 0..1. */
typedef struct { float speed; } haptics_motor;

typedef struct {
    float body, rough;          /* the effect now: its swing, and what is finer than it */
    float x2, d2;               /* smoothed squares of signal and slope: their ratio is the pitch */
    float peak;                 /* the last beat's height, fading */
    float slow;                 /* follows body slowly: what rises above it is a hit */
    haptics_motor large, small;
    float tap_left, tap_wait;   /* ms: of the tap under way; until the next may start */
} haptics_env;

/* The samples of the newest blocks (at most `max` blocks) in the bytes that
 * end at the write position, oldest first. Blocks found, -1 if the bytes are
 * not a haptic ring's. A block has room for four controllers: *lane is the one
 * wanted, or -1 to take the first there is and tell. ids: the newest block's
 * device ids, 0xffffffff where there is none. */
int  haptics_blocks(const uint8_t *tail, int len, float *out, int max, int *lane, uint32_t ids[4]);
/* One block. The ring holds only about half of each 5.33 ms, so blocks do not
 * join up: each is measured by itself, never across a seam. */
void haptics_feed(haptics_env *e, const float s[HAPTICS_N]);
float haptics_pitch(const haptics_env *e);      /* Hz, 0 when still */
/* What to send now, dt ms after the last time. live 0: no signal, spin down.
 * trig_l, trig_r: what the triggers' effects ask, 0..1 (trigfx.h). */
void haptics_drive(haptics_env *e, const haptics_tune *t, float dt, int live, float trig_l,
                   float trig_r, uint8_t *large, uint8_t *small);

/* The console side. Call from the one thread that also changes credentials. */
void haptics_poll(long now, int wanted);
/* The motors of the pad in `slot`; device: its virtual pad's id, as the ring names it. 0, 0 while off. */
void haptics_get(long now, int slot, uint32_t device, float trig_l, float trig_r, uint8_t *large, uint8_t *small);
extern int haptics_rate;                /* ms between motor updates */
void haptics_load(const char *path);
/* The /api/haptics and /tune requests: the length put in out, 0 if not one of them. */
int  haptics_web(const char *method, const char *path, char *out, int size);

#endif

/* A game's adaptive-trigger effect as vibration, for pads whose triggers cannot push back.
 * Modes and layout from cemitoc's OmniPad-CE fork (GPL-3.0). Resistance becomes a tick where a
 * finger would meet it or break through it; vibration stays vibration. */
#ifndef OCTET_TRIGFX_H
#define OCTET_TRIGFX_H
#include <stdint.h>

#define TRIGFX_LEN 11           /* mode, then 10 parameters */

typedef struct { int in, past, held; uint8_t fx[TRIGFX_LEN]; long tick_until; float tick; } trigfx;

/* Motor speed, 0..1, for the trigger pressed to pos (0..255) at now (ms). */
float trigfx_level(trigfx *t, const uint8_t e[TRIGFX_LEN], uint8_t pos, long now);
#endif

/* Adaptive-trigger effects as vibration. Runs on the PC. */
#include "trigfx.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
int main(void)
{
    trigfx t;
    uint8_t off[11] = { 5 }, gun[11] = { 0x25, 0x24, 0, 7 }, buzz[11] = { 0x26, 0xff, 3, 0xff, 0xff, 0xff, 0x3f, 0, 0, 40 }, slow[11] = { 6, 5, 200, 20 }, junk[11];
    long n; int i, on = 0;
    memset(&t, 0, sizeof t);
    for (i = 0; i < 256; i++) CHECK(trigfx_level(&t, off, (uint8_t)i, i) == 0, "off is still");
    CHECK(trigfx_level(&t, gun, 10, 1000) == 0, "before the weapon's zone");
    CHECK(trigfx_level(&t, gun, 80, 1010) > 0.2f, "a tick where it is met");
    CHECK(trigfx_level(&t, gun, 80, 1100) == 0, "holding is still");
    CHECK(trigfx_level(&t, gun, 160, 1200) > 0.9f, "it breaks");
    CHECK(trigfx_level(&t, gun, 160, 1300) == 0, "past it is still");
    CHECK(trigfx_level(&t, gun, 80, 1400) == 0, "no second tick on the way back");
    CHECK(trigfx_level(&t, gun, 0, 1500) == 0, "released");
    CHECK(trigfx_level(&t, gun, 255, 1600) > 0.9f, "a digital trigger, or a pull faster than the reports, breaks too");
    CHECK(trigfx_level(&t, gun, 255, 1700) == 0, "once");
    CHECK(trigfx_level(&t, gun, 0, 1800) == 0 && trigfx_level(&t, gun, 255, 1900) > 0.9f, "and again at the next pull");
    CHECK(trigfx_level(&t, off, 255, 2000) == 0, "effect off while held");
    CHECK(trigfx_level(&t, gun, 255, 2100) == 0, "an effect that arrives while the trigger is held is no shot");
    CHECK(trigfx_level(&t, gun, 255, 2110) == 0, "nor later");
    CHECK(trigfx_level(&t, gun, 0, 2200) == 0 && trigfx_level(&t, gun, 255, 2300) > 0.9f, "the next pull is");
    memset(&t, 0, sizeof t);
    CHECK(trigfx_level(&t, buzz, 128, 0) > 0.9f && trigfx_level(&t, buzz, 0, 1) == 0, "vibration only while pressed");
    for (n = 0; n < 1000; n++) on += trigfx_level(&t, slow, 100, n) > 0;
    CHECK(on > 400 && on < 600, "a slow one beats");
    for (n = 0; n < 200000; n++) { float v; for (i = 0; i < 11; i++) junk[i] = (uint8_t)(n * (i + 7) * 2654435761u >> 13); v = trigfx_level(&t, junk, (uint8_t)n, n); if (!(v >= 0 && v <= 1.001f)) { CHECK(0, "out of range"); break; } }
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}

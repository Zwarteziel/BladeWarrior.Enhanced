/* Blade Warrior Enhanced - sound: the game's PC speaker tones played on the
 * AdLib with a softer instrument, new sound effects after the Amiga version
 * (sword swings, hits, picking up), thunder after the lightning, and the
 * title theme. GPL-3.0-or-later. */
#include "bw.h"
#include "game.h"
#include "music.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef PIT_HZ
#define PIT_HZ 1193182.0
#endif

/* ---- the PC speaker played on the AdLib ----
 * Blade Warrior plays its sound effects as a series of tones on the PC
 * speaker (a new tone or silence every 55 ms, from its timer interrupt).
 * In AdLib mode every tone is played on OPL2 channel 0 instead, with a
 * softer instrument: a new pitch is a new note, silence lets it ring out. */
/* The instruments for the speaker tones (see adl_note), chosen with the
 * help of tools/sfxdemo.c. Registers 20, 40, 60, 80 and E0 of the modulator
 * and the carrier, and C0 (feedback / connection). */
typedef struct { uint8_t mod[5], car[5], c0; } AdlPatch;
static const AdlPatch adl_patches[ADL_INSTRUMENTS] = {
    {{0x22, 0x22, 0xF3, 0x45, 0}, {0x21, 0x02, 0xE3, 0x35, 0}, 0x06}, /* clarinet: hollow, woody */
    {{0x61, 0x34, 0xD4, 0x45, 0}, {0x61, 0x02, 0xC3, 0x35, 0}, 0x02}, /* flute: almost pure, slight vibrato */
    {{0x21, 0x0A, 0xF3, 0x25, 0}, {0x22, 0x14, 0xF3, 0x25, 0}, 0x01}, /* organ: two sines an octave apart */
    {{0x01, 0x24, 0xF6, 0x76, 0}, {0x01, 0x00, 0xF4, 0x55, 0}, 0x06}, /* marimba: struck wood, dies away */
};

void bw_adl_patch(Machine *m) {
    /* the same instrument on channels 0 and 1, used in turn (see adl_note) */
    const AdlPatch *p = &adl_patches[B.adl_instr >= 0 && B.adl_instr < ADL_INSTRUMENTS ? B.adl_instr : 0];
    static const uint8_t base[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
    machine_opl_write(m, 0x01, 0x20);
    for (int ch = 0; ch < 2; ch++) {
        for (int r = 0; r < 5; r++) {
            machine_opl_write(m, (uint16_t)(base[r] + ch), p->mod[r]);
            machine_opl_write(m, (uint16_t)(base[r] + ch + 3), p->car[r]);
        }
        machine_opl_write(m, (uint16_t)(0xC0 + ch), (uint8_t)(p->c0 | 0x30));   /* 0x30: both outputs in OPL3 mode */
        machine_opl_write(m, (uint16_t)(0xB0 + ch), 0x00);
    }
    B.adl_on = 0; B.adl_ch = 0; B.adl_b0 = 0;
    B.adl_ready = 1;
}

void bw_set_instrument(Machine *m, int instr) {
    B.adl_instr = instr;
    if (m->audio_rate <= 0) return;
    machine_audio_sync(m);
    bw_adl_patch(m);
    bw_speaker_to_opl(m, 0);
}

/* A new pitch starts on the other channel, so that it gets a fresh attack
 * while the previous note rings out; silence releases the current note. */
static void adl_note_raw(Machine *m, double f, int on);
static void adl_note(Machine *m, double f, int on) {
    machine_logf(m, 3, "adl %s %.0f\n", on ? "on" : "off", f);
    machine_audio_sync(m);
    adl_note_raw(m, f, on);
}
static void adl_note_raw(Machine *m, double f, int on) {
    if (B.adl_on) machine_opl_write(m, (uint16_t)(0xB0 + B.adl_ch), (uint8_t)(B.adl_b0 & 0x1F));
    if (!on) { B.adl_on = 0; return; }
    if (B.adl_on) B.adl_ch ^= 1;
    int block = 0; double fn = f * 1048576.0 / 49716.0; /* 2^20 / OPL clock */
    while (fn >= 1024.0 && block < 7) { fn /= 2; block++; }
    int fnum = (int)(fn + 0.5); if (fnum > 1023) fnum = 1023;
    machine_opl_write(m, (uint16_t)(0xA0 + B.adl_ch), (uint8_t)(fnum & 0xFF));
    B.adl_b0 = (uint8_t)(0x20 | (block << 2) | (fnum >> 8));
    machine_opl_write(m, (uint16_t)(0xB0 + B.adl_ch), B.adl_b0);
    B.adl_on = 1;
}

/* ---- new sound effects on the AdLib ----
 * The DOS game swings the sword in silence and plays a short tune (EFGH)
 * when the knight hits an enemy. With effects on (AdLib mode), BWE plays a
 * swish for every swing and a struck-metal sound instead of that tune,
 * and the same metal, ringing clean, when an enemy hits the knight (CCCCBA),
 * after the sounds of the Amiga version. Designed with tools/sfxdesign.c.
 * A voice is an FM patch whose pitch, carrier level and modulator level
 * follow keyframes; 'jit' hops the pitch at random four times a
 * millisecond, which turns a sine into a band of noise. Channels 2–6 (the
 * speaker tones use 0 and 1); thunder on channels 7 and 8. */
typedef struct { uint16_t ms; float hz; uint8_t att, mtl; float jit; } SfxKey;
typedef struct { uint8_t mod[5], car[5], c0; int n; SfxKey k[11]; } SfxVoice;
typedef struct { int nv, ch; SfxVoice v[2]; } SfxDef;
#define SFX_SUS(mult) (0x20 | (mult))
#define SFX_PLAIN_MOD {SFX_SUS(1), 0x3F, 0xF0, 0x0F, 0}
#define SFX_SINE_CAR  {SFX_SUS(1), 0x3F, 0xF0, 0x0F, 0}
static const SfxDef sfx_defs[SFX_COUNT] = {
    /* sword swing: a band of noise rising to 1400 Hz and falling away */
    {1, 2, {{SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 6, {
        {0, 800, 40, 63, .35f}, {25, 950, 8, 63, .4f}, {70, 1400, 2, 63, .4f}, {110, 1300, 6, 63, .45f},
        {150, 600, 16, 63, .5f}, {190, 350, 40, 63, .5f}}}}},
    /* hitting an enemy: a dull impact and a rattling ring of 1840/2450/3060 Hz */
    {2, 3, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 4, {
            {0, 500, 0, 63, .5f}, {25, 350, 4, 63, .5f}, {70, 220, 24, 63, .5f}, {100, 180, 63, 63, .5f}}},
        {{SFX_SUS(1), 0x2A, 0xF0, 0x0F, 0}, {SFX_SUS(4), 0x3F, 0xF0, 0x0F, 0}, 0x00, 11, {
            {0, 612, 63, 0x2A}, {8, 612, 4, 0x2A}, {30, 612, 30, 0x2C}, {45, 612, 6, 0x2C},
            {70, 612, 32, 0x2E}, {85, 612, 10, 0x2E}, {115, 612, 34, 0x30}, {130, 612, 14, 0x30},
            {170, 612, 28, 0x32}, {260, 612, 34, 0x34}, {300, 612, 63, 0x34}}}}},
    /* overhead and backhand swing: shorter and sharper, up to 1800 Hz */
    {1, 2, {{SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 5, {
        {0, 1000, 30, 63, .4f}, {15, 1300, 4, 63, .45f}, {50, 1800, 2, 63, .45f},
        {90, 800, 14, 63, .5f}, {125, 400, 46, 63, .5f}}}}},
    /* an enemy hits the knight: an impact and a clean ring of 1840/2450/3060 Hz */
    {2, 5, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 4, {
            {0, 700, 0, 63, .6f}, {20, 500, 6, 63, .6f}, {50, 300, 26, 63, .6f}, {80, 250, 63, 63, .6f}}},
        {{SFX_SUS(1), 0x28, 0xF0, 0x0F, 0}, {SFX_SUS(4), 0x3F, 0xF0, 0x0F, 0}, 0x00, 4, {
            {0, 612, 63, 0x28}, {6, 612, 4, 0x28}, {200, 612, 20, 0x2E}, {380, 612, 63, 0x34}}}}},
    /* thunder far away: a soft rolling rumble */
    {2, 7, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 10, {
            {0, 90, 63, 63, .6f}, {150, 90, 14, 63, .6f}, {400, 80, 8, 63, .6f}, {700, 85, 14, 63, .6f},
            {900, 75, 6, 63, .6f}, {1300, 70, 12, 63, .6f}, {1600, 65, 10, 63, .6f}, {2100, 60, 20, 63, .6f},
            {2600, 55, 30, 63, .6f}, {3000, 50, 63, 63, .6f}}},
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 7, {
            {0, 150, 63, 63, .8f}, {200, 140, 27, 63, .8f}, {450, 130, 21, 63, .8f}, {800, 125, 29, 63, .8f},
            {1000, 120, 23, 63, .8f}, {1600, 105, 37, 63, .8f}, {2200, 95, 63, 63, .8f}}}}},
    /* thunder near: a crack (noise from the modulator's feedback), then a heavy rumble */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 4, {
            {0, 3000, 2, 0}, {60, 2000, 6, 0}, {200, 1000, 20, 0}, {350, 600, 63, 0}}},
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 9, {
            {0, 140, 20, 63, .6f}, {50, 120, 2, 63, .6f}, {300, 100, 4, 63, .6f}, {600, 90, 10, 63, .6f},
            {800, 85, 4, 63, .6f}, {1200, 75, 10, 63, .6f}, {1800, 65, 16, 63, .6f}, {2400, 55, 28, 63, .6f},
            {2900, 50, 63, 63, .6f}}}}},
    /* thunder overhead: a tearing crack and rolls */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 6, {
            {0, 4000, 0, 0}, {30, 3000, 10, 0}, {60, 3500, 2, 0}, {120, 2000, 14, 0}, {250, 1200, 24, 0}, {400, 800, 63, 0}}},
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 10, {
            {0, 300, 30, 63, .7f}, {40, 220, 2, 63, .7f}, {250, 150, 6, 63, .65f}, {500, 110, 14, 63, .6f},
            {700, 100, 6, 63, .6f}, {1000, 90, 16, 63, .6f}, {1300, 85, 8, 63, .6f}, {1900, 70, 18, 63, .6f},
            {2500, 60, 30, 63, .6f}, {3000, 55, 63, 63, .6f}}}}},
    /* thunder far away, the other roll: it grows, then rolls twice */
    {2, 7, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 10, {
            {0, 70, 63, 63, .6f}, {300, 75, 20, 63, .6f}, {650, 85, 6, 63, .6f}, {950, 80, 16, 63, .6f},
            {1150, 70, 18, 63, .6f}, {1500, 75, 8, 63, .6f}, {1900, 65, 14, 63, .6f}, {2400, 58, 22, 63, .6f},
            {2900, 52, 32, 63, .6f}, {3300, 48, 63, 63, .6f}}},
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 7, {
            {0, 120, 63, 63, .8f}, {350, 125, 33, 63, .8f}, {650, 135, 23, 63, .8f}, {1000, 120, 35, 63, .8f},
            {1500, 110, 27, 63, .8f}, {2000, 95, 39, 63, .8f}, {2500, 85, 63, 63, .8f}}}}},
    /* thunder near, the other: a duller boom, then rolls */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 4, {
            {0, 1500, 4, 0}, {80, 1000, 8, 0}, {250, 600, 22, 0}, {400, 400, 63, 0}}},
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 10, {
            {0, 110, 16, 63, .6f}, {60, 100, 0, 63, .6f}, {350, 90, 8, 63, .6f}, {550, 95, 2, 63, .6f},
            {900, 80, 12, 63, .6f}, {1150, 85, 6, 63, .6f}, {1600, 70, 14, 63, .6f}, {2200, 60, 22, 63, .6f},
            {2700, 52, 32, 63, .6f}, {3100, 48, 63, 63, .6f}}}}},
    /* thunder overhead, the other: three crackles, then a long roll */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 9, {
            {0, 3500, 0, 0}, {40, 2500, 16, 0}, {70, 3800, 2, 0}, {110, 2500, 18, 0},
            {150, 3000, 4, 0}, {220, 2000, 16, 0}, {320, 1200, 26, 0}, {450, 800, 40, 0}, {520, 700, 63, 0}}},
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 9, {
            {0, 260, 34, 63, .7f}, {60, 200, 4, 63, .7f}, {180, 170, 2, 63, .65f}, {450, 120, 8, 63, .6f},
            {800, 100, 10, 63, .6f}, {1200, 85, 12, 63, .6f}, {1800, 72, 18, 63, .6f}, {2500, 60, 30, 63, .6f},
            {3100, 52, 63, 63, .6f}}}}},
    /* thunder far away, as on the Amiga: a broad rumble that swells and rolls on */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 11, {
            {0, 110, 40, 40, 1.4f}, {150, 110, 0, 40, 1.4f}, {500, 108, 1, 40, 1.4f}, {900, 105, 11, 40, 1.4f}, {1200, 105, 8, 40, 1.4f}, {1500, 100, 12, 40, 1.4f}, {2000, 100, 15, 40, 1.4f}, {2400, 98, 13, 40, 1.4f}, {3000, 95, 19, 40, 1.4f}, {3600, 92, 27, 40, 1.4f}, {4000, 90, 63, 40, 1.4f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 8, {
            {0, 140, 50, 30, 1.0f}, {150, 140, 2, 30, 1.0f}, {500, 135, 2, 30, 1.0f}, {1000, 130, 5, 30, 1.0f}, {2000, 125, 7, 30, 1.0f}, {3000, 120, 10, 30, 1.0f}, {3600, 115, 16, 30, 1.0f}, {4000, 110, 63, 30, 1.0f}}}}},
    /* thunder far away, as on the Amiga, the other roll */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 100, 40, 40, 1.4f}, {250, 100, 2, 40, 1.4f}, {600, 105, 0, 40, 1.4f}, {1000, 100, 10, 40, 1.4f}, {1400, 100, 14, 40, 1.4f}, {1800, 98, 9, 40, 1.4f}, {2300, 95, 14, 40, 1.4f}, {2900, 92, 18, 40, 1.4f}, {3500, 90, 25, 40, 1.4f}, {4200, 88, 63, 40, 1.4f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 8, {
            {0, 130, 50, 30, 1.0f}, {250, 130, 4, 30, 1.0f}, {600, 135, 2, 30, 1.0f}, {1200, 130, 5, 30, 1.0f}, {1800, 125, 4, 30, 1.0f}, {2600, 120, 8, 30, 1.0f}, {3500, 115, 14, 30, 1.0f}, {4200, 110, 63, 30, 1.0f}}}}},
    /* thunder near, as on the Amiga: louder, with a bright onset */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 120, 20, 40, 1.4f}, {40, 120, 0, 40, 1.4f}, {400, 115, 0, 40, 1.4f}, {800, 110, 4, 40, 1.4f}, {1100, 108, 2, 40, 1.4f}, {1600, 105, 7, 40, 1.4f}, {2200, 100, 10, 40, 1.4f}, {2900, 95, 15, 40, 1.4f}, {3500, 92, 23, 40, 1.4f}, {4000, 90, 63, 40, 1.4f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 8, {
            {0, 300, 0, 20, 1.0f}, {150, 200, 0, 26, 1.0f}, {300, 140, 1, 30, 1.0f}, {800, 135, 3, 30, 1.0f}, {1600, 130, 5, 30, 1.0f}, {2600, 120, 8, 30, 1.0f}, {3500, 115, 14, 30, 1.0f}, {4000, 110, 63, 30, 1.0f}}}}},
    /* thunder overhead, as on the Amiga: a double onset */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 110, 24, 40, 1.4f}, {50, 110, 2, 40, 1.4f}, {150, 115, 0, 40, 1.4f}, {500, 112, 1, 40, 1.4f}, {900, 108, 5, 40, 1.4f}, {1300, 105, 3, 40, 1.4f}, {1900, 100, 8, 40, 1.4f}, {2600, 95, 12, 40, 1.4f}, {3400, 92, 20, 40, 1.4f}, {4000, 90, 63, 40, 1.4f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 320, 0, 18, 1.0f}, {60, 250, 1, 26, 1.0f}, {110, 320, 0, 18, 1.0f}, {250, 180, 0, 26, 1.0f}, {450, 140, 1, 30, 1.0f}, {1000, 135, 4, 30, 1.0f}, {2000, 125, 6, 30, 1.0f}, {3000, 118, 10, 30, 1.0f}, {3700, 112, 16, 30, 1.0f}, {4200, 110, 63, 30, 1.0f}}}}},
    /* thunder overhead, the other: three crackles, then a heavy roll that swells once more */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 100, 20, 40, 1.4f}, {40, 100, 0, 40, 1.4f}, {200, 105, 0, 40, 1.4f}, {600, 100, 2, 40, 1.4f}, {1000, 98, 6, 40, 1.4f}, {1400, 100, 2, 40, 1.4f}, {2000, 95, 6, 40, 1.4f}, {2700, 90, 11, 40, 1.4f}, {3600, 86, 19, 40, 1.4f}, {4400, 84, 63, 40, 1.4f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 340, 0, 16, 1.0f}, {50, 260, 6, 26, 1.0f}, {90, 340, 0, 16, 1.0f}, {150, 260, 6, 26, 1.0f}, {200, 330, 0, 18, 1.0f}, {400, 180, 1, 26, 1.0f}, {800, 140, 4, 30, 1.0f}, {1400, 145, 3, 30, 1.0f}, {2600, 125, 9, 30, 1.0f}, {4400, 110, 63, 30, 1.0f}}}}},
    /* thunder near, the other: a bright onset and a second roll after a second */
    {2, 7, {
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 115, 24, 40, 1.4f}, {50, 115, 1, 40, 1.4f}, {350, 110, 3, 40, 1.4f}, {700, 105, 8, 40, 1.4f}, {1100, 108, 2, 40, 1.4f}, {1500, 105, 1, 40, 1.4f}, {2000, 100, 7, 40, 1.4f}, {2700, 95, 12, 40, 1.4f}, {3500, 90, 18, 40, 1.4f}, {4300, 86, 63, 40, 1.4f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 9, {
            {0, 280, 0, 20, 1.0f}, {120, 220, 2, 26, 1.0f}, {300, 150, 4, 30, 1.0f}, {700, 140, 8, 30, 1.0f}, {1100, 150, 2, 26, 1.0f}, {1500, 140, 3, 30, 1.0f}, {2300, 125, 8, 30, 1.0f}, {3400, 115, 13, 30, 1.0f}, {4300, 105, 63, 30, 1.0f}}}}},
    /* picking up from the air: a bag flap, three soft hits */
    {2, 3, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 11, {
            {0, 304, 63, 63, 1.50f}, {8, 304, 6, 63, 1.50f}, {60, 264, 20, 63, 1.50f}, {150, 256, 30, 63, 1.50f}, {162, 288, 2, 63, 1.50f}, {220, 256, 22, 63, 1.50f}, {255, 272, 10, 63, 1.50f}, {265, 288, 0, 63, 1.50f}, {330, 240, 18, 63, 1.50f}, {420, 224, 36, 63, 1.50f}, {470, 208, 63, 63, 1.50f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 10, {
            {0, 2500, 63, 0, 0.00f}, {8, 2500, 18, 0, 0.00f}, {60, 2500, 32, 0, 0.00f}, {150, 2500, 40, 0, 0.00f}, {162, 2500, 16, 0, 0.00f}, {220, 2500, 32, 0, 0.00f}, {265, 2500, 14, 0, 0.00f}, {330, 2500, 30, 0, 0.00f}, {420, 2500, 44, 0, 0.00f}, {470, 2500, 63, 0, 0.00f}}}}},
    /* picking up from the ground: something slides into the bag */
    {2, 3, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 7, {
            {0, 400, 63, 63, 1.50f}, {27, 416, 24, 63, 1.50f}, {90, 480, 12, 63, 1.50f}, {148, 512, 8, 63, 1.50f}, {189, 480, 12, 63, 1.50f}, {225, 416, 30, 63, 1.50f}, {252, 384, 63, 63, 1.50f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 7, {
            {0, 3000, 63, 0, 0.00f}, {27, 3000, 26, 0, 0.00f}, {90, 3000, 12, 0, 0.00f}, {148, 3000, 6, 0, 0.00f}, {189, 3000, 10, 0, 0.00f}, {225, 3000, 28, 0, 0.00f}, {252, 3000, 63, 0, 0.00f}}}}},
    /* a spell (fireball) hits an enemy: a dull thud that dies away */
    {2, 3, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 8, {
            {0, 264, 63, 63, 1.50f}, {10, 264, 0, 63, 1.50f}, {60, 240, 6, 63, 1.50f}, {150, 224, 16, 63, 1.50f}, {250, 208, 24, 63, 1.50f}, {300, 216, 20, 63, 1.50f}, {450, 208, 30, 63, 1.50f}, {560, 192, 63, 63, 1.50f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 8, {
            {0, 2200, 63, 0, 0.00f}, {10, 2200, 12, 0, 0.00f}, {60, 2200, 20, 0, 0.00f}, {150, 2200, 30, 0, 0.00f}, {250, 2200, 38, 0, 0.00f}, {300, 2200, 32, 0, 0.00f}, {450, 2200, 42, 0, 0.00f}, {560, 2200, 63, 0, 0.00f}}}}},
    /* picking up from the ground, the other: quicker, sliding down in pitch */
    {2, 3, {
        {SFX_PLAIN_MOD, SFX_SINE_CAR, 0x00, 7, {
            {0, 520, 63, 63, 1.50f}, {15, 540, 14, 63, 1.50f}, {60, 500, 8, 63, 1.50f}, {120, 440, 12, 63, 1.50f}, {180, 380, 22, 63, 1.50f}, {240, 340, 40, 63, 1.50f}, {265, 320, 63, 63, 1.50f}}},
        {{SFX_SUS(1), 0x00, 0xF0, 0x0F, 0}, SFX_SINE_CAR, 0x0E, 7, {
            {0, 3200, 63, 0, 0.00f}, {15, 3200, 14, 0, 0.00f}, {60, 3000, 8, 0, 0.00f}, {120, 2800, 14, 0, 0.00f}, {180, 2600, 26, 0, 0.00f}, {240, 2400, 40, 0, 0.00f}, {265, 2400, 63, 0, 0.00f}}}}},
};
static const uint8_t opl_opbase[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
static const uint8_t opl_opoff[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};

static void sfx_pitch(Machine *m, int ch, double f, int on) {
    int block = 0; double fn = f * 1048576.0 / 49716.0;
    while (fn >= 1024.0 && block < 7) { fn /= 2; block++; }
    int fnum = (int)(fn + 0.5); if (fnum > 1023) fnum = 1023;
    machine_opl_write(m, (uint16_t)(0xA0 + ch), (uint8_t)fnum);
    machine_opl_write(m, (uint16_t)(0xB0 + ch), (uint8_t)((on ? 0x20 : 0) | (block << 2) | (fnum >> 8)));
}

static void sfx_off(Machine *m, int id) {
    const SfxDef *d = &sfx_defs[id];
    for (int v = 0; v < d->nv; v++) machine_opl_write(m, (uint16_t)(0xB0 + d->ch + v), 0);
    B.sfx_active[id] = 0;
}

/* one register update of every playing effect: GameInfo.audio_tick, 4000
 * times a second of sound */
void bw_audio_tick(Machine *m) {
    int any = 0;
    /* the pick-up tune (zyzy): an octave lower and twice as fast, with the
     * chosen instrument: four tones of 27.5 ms */
    if (B.pick_active) {
        static const double pick_hz[4] = {740, 730, 740, 730};
        int step = (int)((m->audio_gen_pos - B.pick_start) * 1000.0 / m->audio_rate / 27.5);
        if (step != B.pick_step) {
            B.pick_step = step;
            if (step < 4) adl_note_raw(m, pick_hz[step], 1);
            else { if (B.adl_on) adl_note_raw(m, 0, 0); B.pick_active = 0; }
        }
        if (B.pick_active) any = 1;
    }
    for (int id = 0; id < SFX_COUNT; id++) {
        if (!B.sfx_active[id]) continue;
        const SfxDef *d = &sfx_defs[id];
        double t = (m->audio_gen_pos - B.sfx_start[id]) * 1000.0 / m->audio_rate;
        int playing = 0;
        for (int v = 0; v < d->nv; v++) {
            const SfxVoice *vo = &d->v[v]; int ch = d->ch + v, i = 0;
            if (t > vo->k[vo->n - 1].ms) { machine_opl_write(m, (uint16_t)(0xB0 + ch), 0); continue; }
            playing = 1;
            while (i < vo->n - 2 && t >= vo->k[i + 1].ms) i++;
            const SfxKey *a = &vo->k[i], *b = &vo->k[i + 1];
            double u = b->ms > a->ms ? (t - a->ms) / (b->ms - a->ms) : 1; if (u > 1) u = 1;
            double hz = a->hz * pow(b->hz / a->hz, u);
            double jit = a->jit + (b->jit - a->jit) * u;
            if (jit > 0) { B.sfx_rng = B.sfx_rng * 1103515245u + 12345u; hz *= exp(jit * (((B.sfx_rng >> 16) & 0xFFFF) / 32768.0 - 1.0)); }
            int att = (int)(a->att + (b->att - a->att) * u + 0.5) + B.sfx_quiet[id], mtl = (int)(a->mtl + (b->mtl - a->mtl) * u + 0.5);
            machine_opl_write(m, (uint16_t)(0x40 + opl_opoff[ch]), (uint8_t)((vo->mod[1] & 0xC0) | mtl));
            if (att > 63) att = 63;
            machine_opl_write(m, (uint16_t)(0x43 + opl_opoff[ch]), (uint8_t)((vo->car[1] & 0xC0) | att));
            sfx_pitch(m, ch, hz, 1);
        }
        if (!playing) B.sfx_active[id] = 0; else any = 1;
    }
    (void)any;
}

void bw_sfx_play(Machine *m, int id) {
    if (m->audio_rate <= 0) return;
    machine_audio_sync(m);
    const SfxDef *d = &sfx_defs[id];
    for (int o = 0; o < SFX_COUNT; o++)   /* an effect on the same channel stops */
        if (o != id && sfx_defs[o].ch == d->ch) B.sfx_active[o] = 0;
    for (int v = 0; v < d->nv; v++) {
        int ch = d->ch + v;
        for (int r = 0; r < 5; r++) {
            machine_opl_write(m, (uint16_t)(opl_opbase[r] + opl_opoff[ch]), d->v[v].mod[r]);
            machine_opl_write(m, (uint16_t)(opl_opbase[r] + opl_opoff[ch] + 3), d->v[v].car[r]);
        }
        machine_opl_write(m, (uint16_t)(0xC0 + ch), (uint8_t)(d->v[v].c0 | 0x30));
    }
    machine_logf(m, 3, "sfx %d\n", id);
    B.sfx_quiet[id] = 0;
    B.sfx_active[id] = 1; B.sfx_start[id] = m->audio_gen_pos;
}

/* Watches the game: DS:060B is the knight's action (8–11 = a sword attack: 8 = overhead,
 * 9 = thrust, 10 = backhand, 11 = low swing),
 * DS:3704 the far pointer of the tone string being played (01D1:7F70),
 * DS:3708 the game's own sound switch. Returns 1 while the EFGH or
 * CCCCBA string plays, whose tones are then left out. */
int bw_sfx_poll(Machine *m) {
    int pick = 0;
    if (m->spk_mode == 1 && m->audio_rate > 0 && B.game_ds) {
        /* the pick-up tune, also with effects off */
        const uint8_t *g = m->mem + ((uint32_t)B.game_ds << 4);
        if (!memcmp(g + 0x1CDD, "zyzy", 5)) {
            uint16_t p = (uint16_t)(g[0x3704] | g[0x3705] << 8), seg = (uint16_t)(g[0x3706] | g[0x3707] << 8);
            pick = seg == B.game_ds && p >= 0x1CDD && p <= 0x1CE1;
            if (g[0x060B] == 3 || g[0x060B] == 4) B.last_reach = g[0x060B];   /* down / up */
            if (pick && (!B.sfx_in_pick || p < B.pick_prev)) {
                if (B.effects) {
                    B.sfx_rng = B.sfx_rng * 1103515245u + 12345u;   /* from the ground: one of two, at random */
                    bw_sfx_play(m, B.last_reach == 4 ? SFX_PICK_AIR : (B.sfx_rng >> 20) & 1 ? SFX_PICK_GROUND2 : SFX_PICK_GROUND);
                }
                else {
                    machine_audio_sync(m);
                    B.pick_active = 1; B.pick_step = -1; B.pick_start = m->audio_gen_pos;
                }
            }
            B.sfx_in_pick = pick; B.pick_prev = p;
        }
    }
    /* thunder, scheduled by lightning_update */
    if (B.thunder_at > 0 && m->time_us / 1000.0 >= B.thunder_at) {
        B.thunder_at = 0;
        const uint8_t *g = B.game_ds ? m->mem + ((uint32_t)B.game_ds << 4) : NULL;
        int game_quiet = g && !memcmp(g + 0x1CAF, "EFGH", 5) && !(g[0x3708] | g[0x3709]); /* Options: sound off */
        if (B.thunder && m->spk_mode == 1 && m->audio_rate > 0 && !game_quiet) {
            bw_sfx_play(m, B.thunder_kind); B.sfx_quiet[B.thunder_kind] = B.thunder_quiet;
        }
    }
    if (!B.effects || m->spk_mode != 1 || m->audio_rate <= 0 || !B.game_ds) return pick;
    const uint8_t *ds = m->mem + ((uint32_t)B.game_ds << 4);
    if (memcmp(ds + 0x1CAF, "EFGH", 5) || memcmp(ds + 0x067F, "CCCCBA", 7)) return 0; /* not the game's data */
    uint16_t p = (uint16_t)(ds[0x3704] | ds[0x3705] << 8), seg = (uint16_t)(ds[0x3706] | ds[0x3707] << 8);
    int in = seg == B.game_ds && p >= 0x1CAF && p <= 0x1CB3;       /* EFGH: an enemy is hit */
    int hurt = seg == B.game_ds && p >= 0x067F && p <= 0x0685;     /* CCCCBA: the knight is hit */
    if (in && (!B.sfx_in_hit || p < B.sfx_prev_ptr)) {
        /* hit by a spell (a flying fireball, 01D1:4862 calls the damage
         * routine for it) or by the sword: the last call of 4862 was just now */
        int spell = B.spell_icount && m->cpu.icount - B.spell_icount < (uint64_t)(m->ips * 80000);
        bw_sfx_play(m, spell ? SFX_PLOF : SFX_HIT);
    }
    if (hurt && (!B.sfx_in_hurt || p < B.sfx_prev_ptr)) bw_sfx_play(m, SFX_HURT);
    B.sfx_in_hit = in; B.sfx_in_hurt = hurt; B.sfx_prev_ptr = p;
    int atk = ds[0x060B] >= 8 && ds[0x060B] <= 11;
    /* 9 thrust (Ctrl+Right) and 11 low swing (Ctrl+Down): the long swish;
     * 8 overhead (Ctrl+Up) and 10 backhand (Ctrl+Left): the short one */
    if (atk && !B.sfx_prev_atk && (ds[0x3708] | ds[0x3709]))
        bw_sfx_play(m, ds[0x060B] == 8 || ds[0x060B] == 10 ? SFX_SWING_SHORT : SFX_SWING);
    B.sfx_prev_atk = atk;
    return in || hurt || pick;
}

void bw_set_thunder(Machine *m, int on) {
    B.thunder = on;
    if (!on) { B.thunder_at = 0; for (int id = 0; id < SFX_COUNT; id++) if (SFX_IS_THUNDER(id)) if (B.sfx_active[id]) sfx_off(m, id); }
}

void bw_set_effects(Machine *m, int on) {
    B.effects = on;
    if (!on) for (int id = 0; id < SFX_COUNT; id++) if (!SFX_IS_THUNDER(id) && B.sfx_active[id]) sfx_off(m, id);
}

/* ---- music: the title theme ----
 * Plays at start-up and in the main menu. It is made by its own OPL3 in the
 * audio thread (music.c); here is only decided whether it is wanted. */
/* start or fade the music as the screen asks (called once per frame) */
void bw_music_update(Machine *m) {
    /* start-up (also when skipped with Esc/Start: until the first main menu) and main menu */
    int want = B.music_on && (B.intro_phase == 1 || (B.intro_phase == 2 && !B.menu_reached) || B.main_menu);
    if (want != B.mus_want) { B.mus_want = want; machine_logf(m, 1, want ? "music starts\n" : "music fades\n"); }
}

/* GameInfo.speaker_to_opl: called after the game changes the speaker gate
 * or the timer 2 pitch (in AdLib mode) */
void bw_speaker_to_opl(Machine *m, int pit) {
    (void)pit;
    if (m->spk_mode != 1 || m->audio_rate <= 0) return;
    if (!B.adl_ready) bw_adl_patch(m);
    uint16_t r = m->pit_reload[2];
    int muted = bw_sfx_poll(m);
    if (muted) { if (B.adl_on && !B.pick_active) adl_note(m, 0, 0); return; }
    if (m->spk_on && r >= 20) {
        if (!B.adl_on || r != B.adl_reload) adl_note(m, PIT_HZ / (double)r, 1);
        B.adl_reload = r;
    } else if (B.adl_on) adl_note(m, 0, 0);
}

/* the speaker mode changed (Ctrl+F4): no note of the other mode rings on */
void bw_speaker_mode_changed(Machine *m) {
    B.spk_mode_seen = m->spk_mode;
    if (m->audio_rate <= 0) return;
    if (B.adl_on) adl_note(m, 0, 0);
    B.pick_active = 0;
    if (m->spk_mode != 1) for (int id = 0; id < SFX_COUNT; id++) if (B.sfx_active[id]) sfx_off(m, id);
    bw_speaker_to_opl(m, 0);
}

/* ---- music: the title theme on an OPL3 of its own (music.c), in the audio
 * thread (GameInfo.audio) ---- */
static void *mus_create(int rate) { return music_create(rate); }
static void mus_update(void *p, Machine *m) { (void)m; music_set_want((MusicPlayer *)p, B.mus_want); }
static void mus_render(void *p, int16_t *out, int frames) { music_render((MusicPlayer *)p, out, frames); }
const GameAudio bw_music_audio = { mus_create, mus_update, mus_render };

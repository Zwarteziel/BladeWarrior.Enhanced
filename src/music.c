/* Blade Warrior Enhanced - the title theme on an OPL3 of its own.
 * Patches and the score come from tools/music (score.py, oplplay.c,
 * gen_music.py). The player is driven by the audio thread (music_render);
 * the main thread only says whether the music is wanted. GPL-3.0-or-later. */
#include "music.h"
#include <math.h>
#include <stdlib.h>
#include <stdatomic.h>   /* want/playing are shared between the main and the audio thread */
#include "../third_party/opl3.h"

typedef struct { uint32_t t10; uint8_t kind, slot, note, vel; int16_t cents; } MusCmd;
#include "music_data.h"
typedef struct { uint8_t m[5], c[5], c0; int vol; } MusPatch;   /* 20 40 60 80 E0 */
static const MusPatch mus_patch[12] = {
    {{0x21, 0x1C, 0x84, 0x15, 0}, {0x61, 0x00, 0x75, 0x16, 1}, 0x06, 0},   /* 0 lead: reed-horn */
    {{0x21, 0x22, 0x84, 0x15, 0}, {0x61, 0x00, 0x75, 0x16, 0}, 0x06, 5},   /* 1 harmony */
    {{0x21, 0x1A, 0xF4, 0x15, 0}, {0x21, 0x00, 0xF3, 0x16, 0}, 0x0A, 1},   /* 2 bass */
    {{0x61, 0x24, 0x51, 0x14, 5}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},   /* 3-5 pad: slow strings */
    {{0x61, 0x24, 0x51, 0x14, 5}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},
    {{0x61, 0x24, 0x51, 0x14, 5}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},
    {{0x02, 0x26, 0xF4, 0x45, 0}, {0x01, 0x00, 0xF3, 0x47, 6}, 0x04, 10},  /* 6 arpeggio: harp */
    {{0x03, 0x22, 0xF6, 0xF5, 0}, {0x01, 0x00, 0xF4, 0xF4, 0}, 0x04, 0},   /* 7 timpani */
    {{0x21, 0x1C, 0x84, 0x15, 0}, {0x61, 0x00, 0x75, 0x16, 1}, 0x06, 0},   /* 8 lead, doubled */
    {{0x61, 0x24, 0x51, 0x14, 5}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},   /* 9-11 pad, doubled */
    {{0x61, 0x24, 0x51, 0x14, 5}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},
    {{0x61, 0x24, 0x51, 0x14, 5}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},
};
static const uint8_t mus_pan[12] = {0x30, 0x20, 0x30, 0x10, 0x30, 0x20, 0x10, 0x30, 0x20, 0x20, 0x10, 0x30};
static const uint8_t opoff[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};
#define MUS_ATT 3        /* the music a little below the sound effects */
#define MUS_FADE 1.5     /* seconds */

struct MusicPlayer {
    opl3_chip opl;
    int rate;
    atomic_int want, playing;
    int play, fading, idx;
    double pos, t0, next, fade0;   /* in samples */
    uint8_t tl[12], key[12];
};

static int mus_ch(int slot) { return slot < 9 ? 9 + slot : 2 + (slot - 9); }
static void wr(MusicPlayer *p, int ch, int reg, uint8_t v) {
    OPL3_WriteReg(&p->opl, (uint16_t)((ch >= 9 ? 0x100 : 0) + reg), v);
}
static void set_tl(MusicPlayer *p, int slot, int fade) {
    int ch = mus_ch(slot), c = ch % 9, tl = p->tl[slot] + fade;
    if (tl > 63) tl = 63;
    wr(p, ch, 0x43 + opoff[c], (uint8_t)((mus_patch[slot].c[1] & 0xC0) | tl));
}
static void note(MusicPlayer *p, const MusCmd *k) {
    int slot = k->slot, ch = mus_ch(slot), c = ch % 9;
    double hz = 440.0 * pow(2.0, (k->note - 69) / 12.0 + k->cents / 1200.0);
    int block = 0; double fn = hz * 1048576.0 / 49716.0;
    while (fn >= 1024.0 && block < 7) { fn /= 2; block++; }
    int fnum = (int)(fn + 0.5); if (fnum > 1023) fnum = 1023;
    if (k->kind == 1) {
        int tl = mus_patch[slot].c[1] + mus_patch[slot].vol + MUS_ATT + (127 - k->vel) / 6;
        p->tl[slot] = (uint8_t)(tl > 63 ? 63 : tl);
        set_tl(p, slot, 0);
        wr(p, ch, 0xB0 + c, (uint8_t)((block << 2) | (fnum >> 8)));   /* retrigger */
    }
    wr(p, ch, 0xA0 + c, (uint8_t)fnum);
    wr(p, ch, 0xB0 + c, (uint8_t)((k->kind ? 0x20 : 0) | (block << 2) | (fnum >> 8)));
    p->key[slot] = k->kind != 0;
}
static void stop_now(MusicPlayer *p) {
    for (int slot = 0; slot < 12; slot++) { int ch = mus_ch(slot); wr(p, ch, 0xB0 + ch % 9, 0); p->key[slot] = 0; }
    p->play = 0; p->fading = 0;
}
static void start(MusicPlayer *p) {
    static const uint8_t base[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
    for (int slot = 0; slot < 12; slot++) {
        int ch = mus_ch(slot), c = ch % 9;
        for (int r = 0; r < 5; r++) {
            wr(p, ch, base[r] + opoff[c], mus_patch[slot].m[r]);
            wr(p, ch, base[r] + opoff[c] + 3, mus_patch[slot].c[r]);
        }
        wr(p, ch, 0xC0 + c, (uint8_t)(mus_patch[slot].c0 | mus_pan[slot]));
        wr(p, ch, 0xB0 + c, 0);
        p->key[slot] = 0;
    }
    p->idx = 0; p->t0 = p->pos; p->next = p->pos;
    p->play = 1; p->fading = 0;
}
static void step(MusicPlayer *p) {
    const int n = (int)(sizeof music_title / sizeof music_title[0]);
    const double loop = MUSIC_LOOP_T10 / 10000.0 * p->rate;
    for (;;) {
        double t10 = (p->pos - p->t0) * 10000.0 / p->rate;
        if (p->idx >= n) {
            if (p->pos - p->t0 < loop) break;
            p->t0 += loop; p->idx = 0;   /* round again: the theme loops */
            continue;
        }
        if (music_title[p->idx].t10 > t10) break;
        note(p, &music_title[p->idx++]);
    }
    if (p->fading) {
        double f = (p->pos - p->fade0) / p->rate / MUS_FADE;
        if (f >= 1.0) { stop_now(p); return; }
        int att = (int)(f * f * 40);
        for (int slot = 0; slot < 12; slot++) if (p->key[slot]) set_tl(p, slot, att);
    }
    p->next = p->pos + p->rate / 1000.0;
}

MusicPlayer *music_create(int rate) {
    MusicPlayer *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->rate = rate;
    OPL3_Reset(&p->opl, (uint32_t)rate);
    OPL3_WriteReg(&p->opl, 0x105, 1);   /* OPL3 mode */
    OPL3_WriteReg(&p->opl, 0x01, 0x20);
    return p;
}
void music_destroy(MusicPlayer *p) { free(p); }
void music_set_want(MusicPlayer *p, int want) { if (p) atomic_store(&p->want, want ? 1 : 0); }
int music_playing(MusicPlayer *p) { return p && atomic_load(&p->playing); }

void music_render(MusicPlayer *p, int16_t *out, int frames) {
    int want = atomic_load(&p->want);
    if (want && (!p->play || p->fading)) { if (p->play) stop_now(p); start(p); }
    else if (!want && p->play && !p->fading) { p->fading = 1; p->fade0 = p->pos; }
    for (int i = 0; i < frames; i++) {
        if (p->play && p->pos >= p->next) step(p);
        OPL3_GenerateResampled(&p->opl, out + i * 2);
        p->pos += 1.0;
    }
    atomic_store(&p->playing, p->play);
}

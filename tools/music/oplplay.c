/* Renders events.txt (score.py) on an emulated OPL2 (AdLib) or OPL3
 * (Sound Blaster Pro 2 / 16) with Nuked-OPL3, to a 44.1 kHz stereo WAV.
 *   oplplay opl2|opl3 events.txt out.wav                GPL-3.0-or-later */
#include "../../third_party/opl3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

typedef struct { uint8_t m[5], c[5], c0; int vol; } Patch;   /* 20 40 60 80 E0 */
/* voices: 0 lead, 1 harmony, 2 bass, 3-5 pad, 6 arpeggio, 7 timpani */
static Patch patch2[8] = {
    {{0x21, 0x1C, 0x84, 0x15, 0}, {0x61, 0x00, 0x75, 0x16, 0}, 0x06, 0},   /* lead: soft reed-horn */
    {{0x21, 0x22, 0x84, 0x15, 0}, {0x61, 0x00, 0x75, 0x16, 0}, 0x06, 5},   /* harmony */
    {{0x21, 0x1A, 0xF4, 0x15, 0}, {0x21, 0x00, 0xF3, 0x16, 0}, 0x0A, 1},   /* bass */
    {{0x61, 0x24, 0x51, 0x14, 0}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},   /* pad: slow strings */
    {{0x61, 0x24, 0x51, 0x14, 0}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},
    {{0x61, 0x24, 0x51, 0x14, 0}, {0x61, 0x00, 0x42, 0x15, 0}, 0x08, 9},
    {{0x02, 0x26, 0xF4, 0x45, 0}, {0x01, 0x00, 0xF3, 0x47, 0}, 0x04, 10},  /* arpeggio: harp */
    {{0x01, 0x10, 0xF6, 0x88, 0}, {0x01, 0x00, 0xF4, 0x37, 0}, 0x0E, 2},   /* timpani */
};
/* OPL3: the same parts, with stereo, a few of the OPL3-only waveforms and
 * the lead and pad doubled a few cents apart on the extra channels */
static Patch patch3[8];
/* timpani variants: the original (a buzzing tone), A a struck membrane
 * (decaying envelope, soft inharmonic partial), B a deep drum with a short
 * pitch drop, C a softer, rounder kettle drum with a pitch drop */
static const Patch timp[4] = {
    {{0x01, 0x10, 0xF6, 0x88, 0}, {0x01, 0x00, 0xF4, 0x37, 0}, 0x0E, 2},
    {{0x05, 0x1E, 0xF7, 0xF6, 0}, {0x01, 0x00, 0xF5, 0xF5, 0}, 0x06, 0},
    {{0x01, 0x18, 0xF8, 0xF6, 0}, {0x01, 0x00, 0xF6, 0xF6, 0}, 0x08, 0},
    {{0x03, 0x22, 0xF6, 0xF5, 0}, {0x01, 0x00, 0xF4, 0xF4, 0}, 0x04, 0},
};
static const int timp_drop[4] = {0, 0, 7, 4};   /* semitones the pitch falls from in the first 80 ms */
static const uint8_t pan3[8] = {0x30, 0x20, 0x30, 0x10, 0x30, 0x20, 0x10, 0x30};  /* 0x10 left, 0x20 right */

static opl3_chip chip;
static int mode3;
static const uint8_t opoff[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};

static void wr(int ch, int reg, uint8_t v) {   /* reg relative to channel bank */
    OPL3_WriteReg(&chip, (uint16_t)((ch >= 9 ? 0x100 : 0) + reg), v);
}
static void set_patch(int ch, const Patch *p, uint8_t pan) {
    static const uint8_t base[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
    int c = ch % 9;
    for (int r = 0; r < 5; r++) {
        wr(ch, base[r] + opoff[c], p->m[r]);
        wr(ch, base[r] + opoff[c] + 3, p->c[r]);
    }
    wr(ch, 0xC0 + c, (uint8_t)(p->c0 | (mode3 ? pan : 0)));
}
static void note(int ch, double hz, int on, const Patch *p, int vel) {
    int c = ch % 9;
    int block = 0; double fn = hz * 1048576.0 / 49716.0;
    while (fn >= 1024.0 && block < 7) { fn /= 2; block++; }
    int fnum = (int)(fn + 0.5); if (fnum > 1023) fnum = 1023;
    if (on == 2) {   /* pitch only (the drum's drop) */
        wr(ch, 0xA0 + c, (uint8_t)fnum);
        wr(ch, 0xB0 + c, (uint8_t)(0x20 | (block << 2) | (fnum >> 8)));
        return;
    }
    if (on) {
        int tl = p->c[1] + p->vol + (127 - vel) / 6; if (tl > 63) tl = 63;
        wr(ch, 0x43 + opoff[c], (uint8_t)((p->c[1] & 0xC0) | tl));
        wr(ch, 0xB0 + c, (uint8_t)((block << 2) | (fnum >> 8)));   /* retrigger */
    }
    wr(ch, 0xA0 + c, (uint8_t)fnum);
    wr(ch, 0xB0 + c, (uint8_t)((on ? 0x20 : 0) | (block << 2) | (fnum >> 8)));
}

typedef struct { double t; int v, n, vel; double d; } Ev;
typedef struct { double t; int ch, on, n, vel, v; double cents; } Cmd;   /* on: 0 off, 1 on, 2 pitch only */
static int cmp(const void *a, const void *b) {
    const Cmd *x = a, *y = b;
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    return x->on - y->on;          /* note-offs first */
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "oplplay opl2|opl3 events.txt out.wav\n"); return 1; }
    mode3 = !strcmp(argv[1], "opl3");
    memcpy(patch3, patch2, sizeof patch2);
    patch3[0].c[4] = 1;   /* lead carrier: half sine, a little reedier */
    patch3[3].m[4] = patch3[4].m[4] = patch3[5].m[4] = 5;  /* pad modulator: OPL3 "camel" sine */
    patch3[6].c[4] = 6;   /* harp: OPL3 square-ish, brighter */
    int tv = argc > 4 ? argv[4][0] - 'A' + 1 : 0;   /* timpani variant: A, B, C */
    if (tv < 0 || tv > 3) tv = 0;
    patch2[7] = timp[tv]; patch3[7] = timp[tv];
    const Patch *P = mode3 ? patch3 : patch2;

    FILE *f = fopen(argv[2], "r"); if (!f) return 1;
    Ev ev[1024]; int ne = 0;
    while (ne < 1024 && fscanf(f, "%lf %d %d %d %lf", &ev[ne].t, &ev[ne].v, &ev[ne].n, &ev[ne].vel, &ev[ne].d) == 5) ne++;
    fclose(f);
    static Cmd cmd[8192]; int nc = 0;
    for (int i = 0; i < ne; i++) {
        int chans[2] = {ev[i].v, -1}; double det[2] = {0, 0};
        if (mode3 && ev[i].v == 0) { chans[1] = 9; det[1] = 7; }               /* lead doubled */
        if (mode3 && ev[i].v >= 3 && ev[i].v <= 5) { chans[1] = 10 + (ev[i].v - 3); det[1] = -8; }  /* pad doubled */
        for (int k = 0; k < 2; k++) {
            if (chans[k] < 0) continue;
            if (!(ev[i].v == 7 && timp_drop[tv])) cmd[nc++] = (Cmd){ev[i].t, chans[k], 1, ev[i].n, ev[i].vel, ev[i].v, det[k]};
            cmd[nc++] = (Cmd){ev[i].t + ev[i].d, chans[k], 0, ev[i].n, ev[i].vel, ev[i].v, det[k]};
            if (ev[i].v == 7 && timp_drop[tv])   /* start higher, fall to the note */
                for (int s = 0; s <= 8; s++)
                    cmd[nc++] = (Cmd){ev[i].t + s * 0.01, 7, s == 0 ? 1 : 2, ev[i].n, ev[i].vel, 7,
                                      100.0 * timp_drop[tv] * (1.0 - s / 8.0) * (1.0 - s / 8.0)};
        }
    }
    qsort(cmd, nc, sizeof cmd[0], cmp);

    OPL3_Reset(&chip, 44100);
    OPL3_WriteReg(&chip, 0x01, 0x20);
    if (mode3) OPL3_WriteReg(&chip, 0x105, 1);
    for (int v = 0; v < 8; v++) set_patch(v, &P[v], pan3[v]);
    if (mode3) {
        set_patch(9, &P[0], 0x20);   /* lead double: right of the centre lead */
        set_patch(10, &P[3], 0x20); set_patch(11, &P[4], 0x10); set_patch(12, &P[5], 0x30);
    }
    double end = cmd[nc - 1].t + 3.0;
    size_t ns = (size_t)(end * 44100), pos = 0;
    int16_t *out = malloc(ns * 4);
    for (int i = 0; i <= nc; i++) {
        double t = i < nc ? cmd[i].t : end;
        size_t to = (size_t)(t * 44100); if (to > ns) to = ns;
        while (pos < to) { OPL3_GenerateResampled(&chip, out + pos * 2); pos++; }
        if (i == nc) break;
        double hz = 440.0 * pow(2.0, (cmd[i].n - 69) / 12.0 + cmd[i].cents / 1200.0);
        note(cmd[i].ch, hz, cmd[i].on, &P[cmd[i].v], cmd[i].vel);
    }
    if (!mode3) for (size_t i = 0; i < ns; i++) out[i * 2 + 1] = out[i * 2];   /* OPL2: mono */
    f = fopen(argv[3], "wb");
    uint32_t data = (uint32_t)ns * 4, riff = 36 + data, sr = 44100, br = 44100 * 4, fmt = 16;
    uint16_t pcm = 1, chn = 2, ba = 4, bps = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&chn, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(out, 4, ns, f); fclose(f);
    return 0;
}

/* Plays the sound effects of Blade Warrior with several AdLib instruments,
 * for choosing one. Writes one WAV file (mono, 22050 Hz) per instrument.
 * The effects are the tone strings of the game: '0'+n = n*20 Hz, ' ' =
 * silence, '!' = a random low tone, one step per timer tick (55 ms).
 *   sfxdemo <output prefix>                                GPL-3.0-or-later */
#include "../third_party/opl3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

typedef struct {
    const char *name;
    uint8_t mod[5], car[5];   /* registers 20, 40, 60, 80, E0 */
    uint8_t c0;               /* feedback / connection */
    int transpose;            /* octaves */
} Patch;

static const Patch patches[] = {
    {"1-huidig",            {0x21, 0x1C, 0xF4, 0x45, 0}, {0x21, 0x02, 0xF3, 0x35, 0}, 0x08, 0},
    {"2-donker-zacht",      {0x21, 0x2C, 0xF4, 0x45, 0}, {0x21, 0x02, 0xF3, 0x35, 0}, 0x04, 0},
    {"3-fluit",             {0x61, 0x34, 0xD4, 0x45, 0}, {0x61, 0x02, 0xC3, 0x35, 0}, 0x02, 0},
    {"4-klarinet",          {0x22, 0x22, 0xF3, 0x45, 0}, {0x21, 0x02, 0xE3, 0x35, 0}, 0x06, 0},
    {"5-orgel",             {0x21, 0x0A, 0xF3, 0x25, 0}, {0x22, 0x14, 0xF3, 0x25, 0}, 0x01, 0},
    {"6-octaaf-lager",      {0x21, 0x1C, 0xF4, 0x45, 0}, {0x21, 0x02, 0xF3, 0x35, 0}, 0x08, -1},
    {"7-houten-klok",       {0x01, 0x24, 0xF6, 0x76, 0}, {0x01, 0x00, 0xF4, 0x55, 0}, 0x06, 0},
    {"8-donker-hoorn",      {0x21, 0x26, 0xA4, 0x45, 0}, {0x21, 0x04, 0xB3, 0x35, 0}, 0x0A, -1},
};

static const char *effects[] = {"ZZABZZ", "CCCCBA", "EFGH", "zyzy", "9 8 7 6", "6 7 8 9", "!!!!!!!!!!"};

static opl3_chip chip;
static int16_t *out; static size_t nout, cap;
static void gen(double sec) {
    size_t n = (size_t)(sec * 44100);
    for (size_t i = 0; i < n; i++) {
        int16_t s[2];
        OPL3_GenerateResampled(&chip, s);
        if (i & 1) continue; /* 22050 Hz */
        if (nout == cap) { cap = cap ? cap * 2 : 1 << 16; out = realloc(out, cap * 2); }
        out[nout++] = s[0];
    }
}

static int ch = 0, on = 0; static uint8_t b0;
static void note(double f, int key) {
    if (on) OPL3_WriteReg(&chip, (uint16_t)(0xB0 + ch), (uint8_t)(b0 & 0x1F));
    if (!key) { on = 0; return; }
    if (on) ch ^= 1;
    int block = 0; double fn = f * 1048576.0 / 49716.0;
    while (fn >= 1024.0 && block < 7) { fn /= 2; block++; }
    int fnum = (int)(fn + 0.5); if (fnum > 1023) fnum = 1023;
    OPL3_WriteReg(&chip, (uint16_t)(0xA0 + ch), (uint8_t)fnum);
    b0 = (uint8_t)(0x20 | (block << 2) | (fnum >> 8));
    OPL3_WriteReg(&chip, (uint16_t)(0xB0 + ch), b0);
    on = 1;
}

static void wav(const char *fn) {
    FILE *f = fopen(fn, "wb");
    uint32_t data = (uint32_t)nout * 2, riff = 36 + data, sr = 22050, br = 44100, fmt = 16;
    uint16_t pcm = 1, chn = 1, ba = 2, bps = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&chn, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bps, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(out, 2, nout, f); fclose(f);
}

int main(int argc, char **argv) {
    const char *prefix = argc > 1 ? argv[1] : "sfx";
    const double tick = 65536.0 / 1193182.0; /* 54.9 ms */
    for (size_t p = 0; p < sizeof patches / sizeof patches[0]; p++) {
        const Patch *pt = &patches[p];
        OPL3_Reset(&chip, 44100);
        OPL3_WriteReg(&chip, 0x01, 0x20);
        for (int c = 0; c < 2; c++) {
            static const uint8_t base[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
            for (int r = 0; r < 5; r++) {
                OPL3_WriteReg(&chip, (uint16_t)(base[r] + c), pt->mod[r]);
                OPL3_WriteReg(&chip, (uint16_t)(base[r] + c + 3), pt->car[r]);
            }
            OPL3_WriteReg(&chip, (uint16_t)(0xC0 + c), pt->c0);
        }
        nout = 0; ch = 0; on = 0; srand(1);
        gen(0.3);
        for (size_t e = 0; e < sizeof effects / sizeof effects[0]; e++) {
            for (const char *s = effects[e]; *s; s++) {
                if (*s == ' ') note(0, 0);
                else {
                    double f = *s == '!' ? 100 + (rand() & 15) : (*s - '0') * 20.0;
                    note(f * pow(2.0, pt->transpose), 1);
                }
                gen(tick);
            }
            note(0, 0);
            gen(0.9);
        }
        char fn[256]; snprintf(fn, sizeof fn, "%s-%s.wav", prefix, pt->name);
        wav(fn);
        printf("%s (%.1f s)\n", fn, nout / 22050.0);
    }
    return 0;
}

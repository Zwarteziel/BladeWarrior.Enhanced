#include <time.h>
/* Blade Warrior Enhanced (emulation layer from SWOTL Enhanced) - emulated PC hardware and timing. GPL-3.0-or-later. */
#include "machine.h"
#include "hle.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#define PIT_HZ 1193182.0
#define VGA_FRAME_US 14268.0   /* 70.086 Hz */
#define VGA_RETRACE_US 1100.0

void machine_logf(Machine *m, int level, const char *fmt, ...) {
    if (level > m->log_level || !m->log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(m->log, "[%9.3f] ", m->time_us / 1000.0);
    vfprintf(m->log, fmt, ap);
    va_end(ap);
    fflush(m->log);
}

/* current emulated time, accurate to the instruction inside a CPU slice */
static inline double now_us(Machine *m) {
    if (m->in_slice) return m->slice_t0 + (double)(m->cpu.icount - m->slice_ic0) / m->ips;
    return m->time_us;
}
static inline void io_delay(Machine *m, double us) {
    if (m->in_slice) {
        m->slice_t0 += us;
        if (now_us(m) >= m->slice_deadline) m->cpu.stop = 1;
    } else m->time_us += us;
}

/* ------------------------------------------------------------------ PIC */
/* tell the CPU whether an IRQ could be taken as soon as IF is set */
static void pic_update(Machine *m) {
    uint8_t pend = m->pic_irr & (uint8_t)~m->pic_imr;
    int ok = 0;
    for (int irq = 0; irq < 8; irq++) {
        if (m->pic_isr & (1 << irq)) break;
        if (pend & (1 << irq)) { ok = 1; break; }
    }
    m->cpu.irq_pending = ok;
}

static void pic_raise(Machine *m, int irq) { m->pic_irr |= (uint8_t)(1 << irq); pic_update(m); }

static void pic_eoi(Machine *m) {
    for (int i = 0; i < 8; i++)
        if (m->pic_isr & (1 << i)) { m->pic_isr &= (uint8_t)~(1 << i); break; }
    pic_update(m);
}

static void deliver_irq(Machine *m) {
    CPU *c = &m->cpu;
    uint8_t pend = m->pic_irr & (uint8_t)~m->pic_imr;
    if (!pend) return;
    if (!(c->fl & F_IF)) return;
    for (int irq = 0; irq < 8; irq++) {
        if (m->pic_isr & (1 << irq)) return; /* higher or equal priority in service */
        if (pend & (1 << irq)) {
            m->pic_irr &= (uint8_t)~(1 << irq);
            m->pic_isr |= (uint8_t)(1 << irq);
            pic_update(m);
            cpu_interrupt(c, (uint8_t)(8 + irq));
            return;
        }
    }
}

/* ------------------------------------------------------------------ PIT */
static double pit_period_us(Machine *m, int ch) {
    uint32_t r = m->pit_reload[ch] ? m->pit_reload[ch] : 65536;
    return r * 1e6 / PIT_HZ;
}

static uint16_t pit_count(Machine *m, int ch) {
    uint32_t r = m->pit_reload[ch] ? m->pit_reload[ch] : 65536;
    double ticks = (now_us(m) - m->pit_start_us[ch]) * PIT_HZ / 1e6;
    uint32_t t = (uint32_t)fmod(ticks, (double)r);
    uint32_t v = r - t;
    if (m->pit_mode[ch] == 3) { v = (v * 2) % r; if (!v) v = r; }
    return (uint16_t)v;
}

static void spk_update(Machine *m);
static void pit_write(Machine *m, int port, uint8_t v) {
    if (port == 0x43) {
        int ch = v >> 6;
        if (ch == 3) return; /* read-back: ignore */
        int rw = (v >> 4) & 3;
        if (rw == 0) { m->pit_latch[ch] = pit_count(m, ch); m->pit_latched[ch] = 2; m->pit_rstate[ch] = 0; return; }
        m->pit_rw[ch] = (uint8_t)rw;
        m->pit_mode[ch] = (uint8_t)((v >> 1) & 7);
        if (m->pit_mode[ch] > 5) m->pit_mode[ch] -= 4;
        m->pit_wstate[ch] = 0; m->pit_rstate[ch] = 0;
        return;
    }
    int ch = port - 0x40;
    switch (m->pit_rw[ch]) {
    case 1: m->pit_reload[ch] = v; break;
    case 2: m->pit_reload[ch] = (uint16_t)(v << 8); break;
    default:
        if (m->pit_wstate[ch] == 0) { m->pit_reload[ch] = (uint16_t)((m->pit_reload[ch] & 0xFF00) | v); m->pit_wstate[ch] = 1; return; }
        m->pit_reload[ch] = (uint16_t)((m->pit_reload[ch] & 0x00FF) | (v << 8)); m->pit_wstate[ch] = 0;
        break;
    }
    m->pit_start_us[ch] = now_us(m);
    if (ch == 2 && !m->pit_wstate[ch]) { machine_logf(m, 3, "spk2 %u\n", m->pit_reload[2]); spk_update(m); }
    if (ch == 0) {
        m->next_irq0_us = now_us(m) + pit_period_us(m, 0);
        machine_logf(m, 1, "PIT ch0 reload=%u (%.2f Hz)\n", m->pit_reload[0], 1e6 / pit_period_us(m, 0));
    }
}

static uint8_t pit_read(Machine *m, int ch) {
    uint16_t v = m->pit_latched[ch] ? m->pit_latch[ch] : pit_count(m, ch);
    uint8_t r;
    int rw = m->pit_rw[ch] ? m->pit_rw[ch] : 3;
    if (rw == 1) r = (uint8_t)v;
    else if (rw == 2) r = (uint8_t)(v >> 8);
    else {
        r = m->pit_rstate[ch] ? (uint8_t)(v >> 8) : (uint8_t)v;
        m->pit_rstate[ch] ^= 1;
    }
    if (m->pit_latched[ch]) m->pit_latched[ch]--;
    return r;
}

/* ------------------------------------------------------------------ OPL */
static void sfx_step(Machine *m);
static void opl_sync(Machine *m) {
    if (m->audio_rate <= 0) return;
    double target = now_us(m) * m->audio_rate / 1e6;
    while (m->audio_gen_pos < target) {
        int16_t s[2];
        if (m->audio_gen_pos >= m->sfx_next) sfx_step(m);
        OPL3_GenerateResampled(&m->opl, s);
        uint32_t used = m->audio_wpos - m->audio_rpos;
        if (used >= AUDIO_RING) m->audio_rpos++; /* overrun: drop oldest */
        uint32_t i = (m->audio_wpos % AUDIO_RING) * 2;
        int spk = 0;
        if (m->spk_on && m->spk_mode == 0) {
            double f = PIT_HZ / (m->pit_reload[2] ? m->pit_reload[2] : 65536);
            spk = fmod(m->audio_gen_pos * f / m->audio_rate, 1.0) < 0.5 ? 3000 : -3000;
        }
        int l = s[0] + spk, r = s[1] + spk;
        if (l > 32767) l = 32767; if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; if (r < -32768) r = -32768;
        m->audio_ring[i] = (int16_t)l; m->audio_ring[i + 1] = (int16_t)r;
        m->audio_wpos++;
        m->audio_gen_pos += 1.0;
    }
}

int machine_audio_pull(Machine *m, int16_t *out, int frames) {
    int n = 0;
    while (n < frames && m->audio_rpos != m->audio_wpos) {
        uint32_t i = (m->audio_rpos % AUDIO_RING) * 2;
        out[n * 2] = m->audio_ring[i]; out[n * 2 + 1] = m->audio_ring[i + 1];
        m->audio_rpos++; n++;
    }
    return n;
}

static uint8_t opl_status(Machine *m) {
    uint8_t st = 0;
    if ((m->opl_ctrl & 1) && !(m->opl_ctrl & 0x40)) {
        double p = (256 - m->opl_timer1) * 80.0;
        if (now_us(m) - m->opl_t1_start >= p) st |= 0x40;
    }
    if ((m->opl_ctrl & 2) && !(m->opl_ctrl & 0x20)) {
        double p = (256 - m->opl_timer2) * 320.0;
        if (now_us(m) - m->opl_t2_start >= p) st |= 0x20;
    }
    if (st) st |= 0x80;
    return st | 0x06;  /* low bits as on a real OPL2 */
}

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

static void adl_patch(Machine *m) {
    /* the same instrument on channels 0 and 1, used in turn (see adl_note) */
    const AdlPatch *p = &adl_patches[m->adl_instr >= 0 && m->adl_instr < ADL_INSTRUMENTS ? m->adl_instr : 0];
    static const uint8_t base[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
    OPL3_WriteReg(&m->opl, 0x01, 0x20);
    for (int ch = 0; ch < 2; ch++) {
        for (int r = 0; r < 5; r++) {
            OPL3_WriteReg(&m->opl, (uint16_t)(base[r] + ch), p->mod[r]);
            OPL3_WriteReg(&m->opl, (uint16_t)(base[r] + ch + 3), p->car[r]);
        }
        OPL3_WriteReg(&m->opl, (uint16_t)(0xC0 + ch), (uint8_t)(p->c0 | 0x30));   /* 0x30: both outputs in OPL3 mode */
        OPL3_WriteReg(&m->opl, (uint16_t)(0xB0 + ch), 0x00);
    }
    m->adl_on = 0; m->adl_ch = 0; m->adl_b0 = 0;
}

void machine_set_instrument(Machine *m, int instr) {
    opl_sync(m);
    m->adl_instr = instr;
    adl_patch(m);
    spk_update(m);
}

/* A new pitch starts on the other channel, so that it gets a fresh attack
 * while the previous note rings out; silence releases the current note. */
static void adl_note_raw(Machine *m, double f, int on);
static void adl_note(Machine *m, double f, int on) {
    machine_logf(m, 3, "adl %s %.0f\n", on ? "on" : "off", f);
    opl_sync(m);
    adl_note_raw(m, f, on);
}
static void adl_note_raw(Machine *m, double f, int on) {
    if (m->adl_on) OPL3_WriteReg(&m->opl, (uint16_t)(0xB0 + m->adl_ch), (uint8_t)(m->adl_b0 & 0x1F));
    if (!on) { m->adl_on = 0; return; }
    if (m->adl_on) m->adl_ch ^= 1;
    int block = 0; double fn = f * 1048576.0 / 49716.0; /* 2^20 / OPL clock */
    while (fn >= 1024.0 && block < 7) { fn /= 2; block++; }
    int fnum = (int)(fn + 0.5); if (fnum > 1023) fnum = 1023;
    OPL3_WriteReg(&m->opl, (uint16_t)(0xA0 + m->adl_ch), (uint8_t)(fnum & 0xFF));
    m->adl_b0 = (uint8_t)(0x20 | (block << 2) | (fnum >> 8));
    OPL3_WriteReg(&m->opl, (uint16_t)(0xB0 + m->adl_ch), m->adl_b0);
    m->adl_on = 1;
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
    OPL3_WriteReg(&m->opl, (uint16_t)(0xA0 + ch), (uint8_t)fnum);
    OPL3_WriteReg(&m->opl, (uint16_t)(0xB0 + ch), (uint8_t)((on ? 0x20 : 0) | (block << 2) | (fnum >> 8)));
}

static void sfx_off(Machine *m, int id) {
    const SfxDef *d = &sfx_defs[id];
    for (int v = 0; v < d->nv; v++) OPL3_WriteReg(&m->opl, (uint16_t)(0xB0 + d->ch + v), 0);
    m->sfx_active[id] = 0;
}

/* one register update of every playing effect (called from opl_sync) */
static void sfx_step(Machine *m) {
    int any = 0;
    /* the pick-up tune (zyzy): an octave lower and twice as fast, with the
     * chosen instrument: four tones of 27.5 ms */
    if (m->pick_active) {
        static const double pick_hz[4] = {740, 730, 740, 730};
        int step = (int)((m->audio_gen_pos - m->pick_start) * 1000.0 / m->audio_rate / 27.5);
        if (step != m->pick_step) {
            m->pick_step = step;
            if (step < 4) adl_note_raw(m, pick_hz[step], 1);
            else { if (m->adl_on) adl_note_raw(m, 0, 0); m->pick_active = 0; }
        }
        if (m->pick_active) any = 1;
    }
    for (int id = 0; id < SFX_COUNT; id++) {
        if (!m->sfx_active[id]) continue;
        const SfxDef *d = &sfx_defs[id];
        double t = (m->audio_gen_pos - m->sfx_start[id]) * 1000.0 / m->audio_rate;
        int playing = 0;
        for (int v = 0; v < d->nv; v++) {
            const SfxVoice *vo = &d->v[v]; int ch = d->ch + v, i = 0;
            if (t > vo->k[vo->n - 1].ms) { OPL3_WriteReg(&m->opl, (uint16_t)(0xB0 + ch), 0); continue; }
            playing = 1;
            while (i < vo->n - 2 && t >= vo->k[i + 1].ms) i++;
            const SfxKey *a = &vo->k[i], *b = &vo->k[i + 1];
            double u = b->ms > a->ms ? (t - a->ms) / (b->ms - a->ms) : 1; if (u > 1) u = 1;
            double hz = a->hz * pow(b->hz / a->hz, u);
            double jit = a->jit + (b->jit - a->jit) * u;
            if (jit > 0) { m->sfx_rng = m->sfx_rng * 1103515245u + 12345u; hz *= exp(jit * (((m->sfx_rng >> 16) & 0xFFFF) / 32768.0 - 1.0)); }
            int att = (int)(a->att + (b->att - a->att) * u + 0.5) + m->sfx_quiet[id], mtl = (int)(a->mtl + (b->mtl - a->mtl) * u + 0.5);
            OPL3_WriteReg(&m->opl, (uint16_t)(0x40 + opl_opoff[ch]), (uint8_t)((vo->mod[1] & 0xC0) | mtl));
            if (att > 63) att = 63;
            OPL3_WriteReg(&m->opl, (uint16_t)(0x43 + opl_opoff[ch]), (uint8_t)((vo->car[1] & 0xC0) | att));
            sfx_pitch(m, ch, hz, 1);
        }
        if (!playing) m->sfx_active[id] = 0; else any = 1;
    }
    m->sfx_next = any ? m->audio_gen_pos + m->audio_rate / 4000.0 : 1e300;
}

static void sfx_play(Machine *m, int id) {
    if (m->audio_rate <= 0) return;
    opl_sync(m);
    const SfxDef *d = &sfx_defs[id];
    for (int o = 0; o < SFX_COUNT; o++)   /* an effect on the same channel stops */
        if (o != id && sfx_defs[o].ch == d->ch) m->sfx_active[o] = 0;
    for (int v = 0; v < d->nv; v++) {
        int ch = d->ch + v;
        for (int r = 0; r < 5; r++) {
            OPL3_WriteReg(&m->opl, (uint16_t)(opl_opbase[r] + opl_opoff[ch]), d->v[v].mod[r]);
            OPL3_WriteReg(&m->opl, (uint16_t)(opl_opbase[r] + opl_opoff[ch] + 3), d->v[v].car[r]);
        }
        OPL3_WriteReg(&m->opl, (uint16_t)(0xC0 + ch), (uint8_t)(d->v[v].c0 | 0x30));
    }
    machine_logf(m, 3, "sfx %d\n", id);
    m->sfx_quiet[id] = 0;
    m->sfx_active[id] = 1; m->sfx_start[id] = m->audio_gen_pos; m->sfx_next = m->audio_gen_pos;
}

/* Watches the game: DS:060B is the knight's action (8–11 = a sword attack: 8 = overhead,
 * 9 = thrust, 10 = backhand, 11 = low swing),
 * DS:3704 the far pointer of the tone string being played (01D1:7F70),
 * DS:3708 the game's own sound switch. Returns 1 while the EFGH or
 * CCCCBA string plays, whose tones are then left out. */
static int sfx_poll(Machine *m) {
    int pick = 0;
    if (m->spk_mode == 1 && m->audio_rate > 0 && m->game_ds) {
        /* the pick-up tune, also with effects off */
        const uint8_t *g = m->mem + ((uint32_t)m->game_ds << 4);
        if (!memcmp(g + 0x1CDD, "zyzy", 5)) {
            uint16_t p = (uint16_t)(g[0x3704] | g[0x3705] << 8), seg = (uint16_t)(g[0x3706] | g[0x3707] << 8);
            pick = seg == m->game_ds && p >= 0x1CDD && p <= 0x1CE1;
            if (g[0x060B] == 3 || g[0x060B] == 4) m->last_reach = g[0x060B];   /* down / up */
            if (pick && (!m->sfx_in_pick || p < m->pick_prev)) {
                if (m->effects) {
                    m->sfx_rng = m->sfx_rng * 1103515245u + 12345u;   /* from the ground: one of two, at random */
                    sfx_play(m, m->last_reach == 4 ? SFX_PICK_AIR : (m->sfx_rng >> 20) & 1 ? SFX_PICK_GROUND2 : SFX_PICK_GROUND);
                }
                else {
                    opl_sync(m);
                    m->pick_active = 1; m->pick_step = -1; m->pick_start = m->audio_gen_pos; m->sfx_next = m->audio_gen_pos;
                }
            }
            m->sfx_in_pick = pick; m->pick_prev = p;
        }
    }
    /* thunder, scheduled by lightning_update */
    if (m->thunder_at > 0 && m->time_us / 1000.0 >= m->thunder_at) {
        m->thunder_at = 0;
        const uint8_t *g = m->game_ds ? m->mem + ((uint32_t)m->game_ds << 4) : NULL;
        int game_quiet = g && !memcmp(g + 0x1CAF, "EFGH", 5) && !(g[0x3708] | g[0x3709]); /* Options: sound off */
        if (m->thunder && m->spk_mode == 1 && m->audio_rate > 0 && !game_quiet) {
            sfx_play(m, m->thunder_kind); m->sfx_quiet[m->thunder_kind] = m->thunder_quiet;
        }
    }
    if (!m->effects || m->spk_mode != 1 || m->audio_rate <= 0 || !m->game_ds) return pick;
    const uint8_t *ds = m->mem + ((uint32_t)m->game_ds << 4);
    if (memcmp(ds + 0x1CAF, "EFGH", 5) || memcmp(ds + 0x067F, "CCCCBA", 7)) return 0; /* not the game's data */
    uint16_t p = (uint16_t)(ds[0x3704] | ds[0x3705] << 8), seg = (uint16_t)(ds[0x3706] | ds[0x3707] << 8);
    int in = seg == m->game_ds && p >= 0x1CAF && p <= 0x1CB3;       /* EFGH: an enemy is hit */
    int hurt = seg == m->game_ds && p >= 0x067F && p <= 0x0685;     /* CCCCBA: the knight is hit */
    if (in && (!m->sfx_in_hit || p < m->sfx_prev_ptr)) {
        /* hit by a spell (a flying fireball, 01D1:4862 calls the damage
         * routine for it) or by the sword: the last call of 4862 was just now */
        int spell = m->cpu.watch2_icount && m->cpu.icount - m->cpu.watch2_icount < (uint64_t)(m->ips * 80000);
        sfx_play(m, spell ? SFX_PLOF : SFX_HIT);
    }
    if (hurt && (!m->sfx_in_hurt || p < m->sfx_prev_ptr)) sfx_play(m, SFX_HURT);
    m->sfx_in_hit = in; m->sfx_in_hurt = hurt; m->sfx_prev_ptr = p;
    int atk = ds[0x060B] >= 8 && ds[0x060B] <= 11;
    /* 9 thrust (Ctrl+Right) and 11 low swing (Ctrl+Down): the long swish;
     * 8 overhead (Ctrl+Up) and 10 backhand (Ctrl+Left): the short one */
    if (atk && !m->sfx_prev_atk && (ds[0x3708] | ds[0x3709]))
        sfx_play(m, ds[0x060B] == 8 || ds[0x060B] == 10 ? SFX_SWING_SHORT : SFX_SWING);
    m->sfx_prev_atk = atk;
    return in || hurt || pick;
}

void machine_set_thunder(Machine *m, int on) {
    m->thunder = on;
    if (!on) { m->thunder_at = 0; for (int id = 0; id < SFX_COUNT; id++) if (SFX_IS_THUNDER(id)) if (m->sfx_active[id]) { opl_sync(m); sfx_off(m, id); } }
}

void machine_set_effects(Machine *m, int on) {
    m->effects = on;
    if (!on) for (int id = 0; id < SFX_COUNT; id++) if (!SFX_IS_THUNDER(id) && m->sfx_active[id]) { opl_sync(m); sfx_off(m, id); }
}

/* ---- music: the title theme ----
 * Plays at start-up and in the main menu. It is made by its own OPL3 in the
 * audio thread (music.c); here is only decided whether it is wanted. */
/* start or fade the music as the screen asks (called once per frame) */
static void music_update(Machine *m) {
    int want = m->music_on && (m->intro_phase == 1 || m->main_menu);
    if (want != m->mus_want) { m->mus_want = want; machine_logf(m, 1, want ? "music starts\n" : "music fades\n"); }
}
void machine_set_music(Machine *m, int on) {
    m->music_on = on;
    music_update(m);
}

/* The main menu and the Options menu (01D1:5C6F and 5B18). A hook where the
 * main menu is shown tells the music to play. The Options menu gets a sixth
 * entry, "Music", above "Sound", and loses Speed and Scroll: its item table
 * (Mouse, Music, Sound, Exit) is written to DS:2A54 (the
 * text "Insufficient memory for smooth scrolling", which never shows with
 * enough memory) with the Music line at DS:2A70, and a hook after the menu
 * call turns the choice back into the game's own numbers. */
static void music_line(Machine *m) {
    uint8_t *d = m->mem + ((uint32_t)m->opt_ds << 4);
    snprintf((char *)d + 0x2A70, 16, "%-7s%8s", "Music", m->music_on ? "Enabled" : "Disabled");
}
static void game_hook(void *ctx, int k) {
    Machine *m = ctx;
    CPU *c = &m->cpu;
    if (k == 0) { m->main_menu = 1; m->menu_left_us = 0; return; }   /* the main menu is shown */
    /* after the Options menu returned its choice in AX */
    uint16_t ax = c->r[AX];
    if (ax == 1) {                                      /* Music: toggle, show the menu again */
        m->music_on = !m->music_on; m->music_changed = 1;
        music_line(m);
        music_update(m);
        c->r[SP] += 0x0C;                               /* the add sp,0Ch the jump skips */
        c->ip = (uint16_t)(c->ip - 0xC2);               /* 5BE6 -> 5B24: draw the menu again */
    } else if (ax == 3) c->r[AX] = 4;                   /* Exit (Sound, 2, is the game's own 2) */
}
static void menu_patch(Machine *m) {
    /* main menu: push ds / mov ax,2AE6 / push ax / push ds / mov ax,2AE0 / push ax / call 5794 */
    static const uint8_t mm[] = {0x1E, 0xB8, 0xE6, 0x2A, 0x50, 0x1E, 0xB8, 0xE0, 0x2A, 0x50, 0xE8};
    /* Options: push ds / mov ax,28E4 / push ax / push ds / mov ax,2A52 / push ax / push ds / mov ax,2A4A / push ax / call 5794 */
    static const uint8_t op[] = {0x1E, 0xB8, 0xE4, 0x28, 0x50, 0x1E, 0xB8, 0x52, 0x2A, 0x50, 0x1E, 0xB8, 0x4A, 0x2A, 0x50, 0xE8};
    uint32_t amm = 0, aop = 0;
    for (uint32_t a = 0x500; a + sizeof op < 0xA0000 && (!amm || !aop); a++) {
        if (m->mem[a] != 0x1E) continue;
        if (!amm && !memcmp(m->mem + a, mm, sizeof mm)) amm = a;
        if (!aop && !memcmp(m->mem + a, op, sizeof op)) aop = a;
    }
    if (!amm || !aop || !m->game_ds) return;
    uint8_t *d = m->mem + ((uint32_t)m->game_ds << 4);
    if (memcmp(d + 0x2A53, "Insufficient", 12) || memcmp(d + 0x29EE, "Sound", 5)) return;
    m->opt_ds = m->game_ds;
    /* the new item table: Mouse, Music, Sound, Exit, end. Speed and Scroll
     * are left out: the frame rate is BWE's, and the scrolling stays smooth */
    uint16_t items[5] = {0x29CE, 0x2A70, 0x29EE, 0x2A0E, 0};
    for (int i = 0; i < 5; i++) {
        d[0x2A54 + i * 4] = (uint8_t)items[i]; d[0x2A55 + i * 4] = (uint8_t)(items[i] >> 8);
        d[0x2A56 + i * 4] = i < 4 ? (uint8_t)m->game_ds : 0; d[0x2A57 + i * 4] = i < 4 ? (uint8_t)(m->game_ds >> 8) : 0;
    }
    d[0x6410] = 0;   /* speed: Fast (one retrace per frame) */
    d[0x640D] = 0;   /* scrolling: Smooth */
    music_line(m);
    m->mem[aop + 2] = 0x54; m->mem[aop + 3] = 0x2A;     /* mov ax,2A54 */
    m->cpu.hook = game_hook; m->cpu.hook_ctx = m;
    m->cpu.hook_lin[0] = amm + 10;                      /* the call of the main menu */
    m->cpu.hook_lin[1] = aop + 18;                      /* after the Options menu call (add sp,0Ch) */
    machine_logf(m, 1, "menus patched (main %05X, options %05X)\n", amm, aop);
}

/* called after the game changes the speaker gate or the timer 2 pitch */
static void spk_update(Machine *m) {
    if (m->spk_mode != 1) return;
    uint16_t r = m->pit_reload[2];
    int muted = sfx_poll(m);
    if (muted) { if (m->adl_on && !m->pick_active) adl_note(m, 0, 0); return; }
    if (m->spk_on && r >= 20) {
        if (!m->adl_on || r != m->adl_reload) adl_note(m, PIT_HZ / (double)r, 1);
        m->adl_reload = r;
    } else if (m->adl_on) adl_note(m, 0, 0);
}

void machine_set_speaker_mode(Machine *m, int mode) {
    if (m->adl_on) adl_note(m, 0, 0);
    m->spk_mode = mode;
    if (mode != 1) for (int id = 0; id < SFX_COUNT; id++) if (m->sfx_active[id]) { opl_sync(m); sfx_off(m, id); }
    spk_update(m);
}

static void opl_write_data(Machine *m, uint8_t v) {
    uint8_t r = m->opl_index;
    if (r == 2) m->opl_timer1 = v;
    else if (r == 3) m->opl_timer2 = v;
    else if (r == 4) {
        if (v & 0x80) { m->opl_ctrl &= 0x03; m->opl_t1_start = m->opl_t2_start = now_us(m); return; }
        if ((v & 1) && !(m->opl_ctrl & 1)) m->opl_t1_start = now_us(m);
        if ((v & 2) && !(m->opl_ctrl & 2)) m->opl_t2_start = now_us(m);
        m->opl_ctrl = v;
        return;
    }
    opl_sync(m);
    OPL3_WriteReg(&m->opl, r, v);
}

/* ------------------------------------------------------------------ VGA */
static uint8_t vga_rd(void *h, uint32_t a);
static void vga_wr(void *h, uint32_t a, uint8_t v);

static void vga_update_mapping(Machine *m) {
    int unchained = !(m->seq[4] & 0x08);
    int graphics = m->vmode == 0x13 || m->vmode == 0x0D || m->vmode == 0x12 || m->vmode == 0x10 || m->vmode == 0x0E;
    int planar = graphics && (unchained || m->vmode != 0x13);
    if (planar != m->planar) {
        machine_logf(m, 1, "VGA planar mode %s (mode %02X seq4=%02X)\n", planar ? "ON" : "off", m->vmode, m->seq[4]);
        if (planar && m->vmode == 0x13) {
            /* convert chained content to planes */
            for (uint32_t i = 0; i < 65536; i++)
                m->vram[(i & 3) * 65536 + (i >> 2)] = m->mem[0xA0000 + i];
        }
        m->planar = planar;
    }
    m->cpu.vga_hooked = planar;
}

static uint8_t vga_rd(void *h, uint32_t a) {
    Machine *m = h;
    uint32_t off = a - 0xA0000;
    for (int p = 0; p < 4; p++) m->latch[p] = m->vram[p * 65536 + off];
    if (m->gc[5] & 0x08) { /* read mode 1: color compare */
        uint8_t res = 0xFF;
        for (int p = 0; p < 4; p++) {
            if (!(m->gc[7] & (1 << p))) continue;
            uint8_t cc = (m->gc[2] & (1 << p)) ? 0xFF : 0x00;
            res &= (uint8_t)~(m->latch[p] ^ cc);
        }
        return res;
    }
    return m->latch[m->gc[4] & 3];
}

static void vga_wr(void *h, uint32_t a, uint8_t v) {
    Machine *m = h;
    uint32_t off = a - 0xA0000;
    uint8_t mask = m->seq[2] & 0x0F;
    int wmode = m->gc[5] & 3;
    int rot = m->gc[3] & 7, func = (m->gc[3] >> 3) & 3;
    uint8_t bm = m->gc[8];
    if (wmode == 0 || wmode == 3) v = (uint8_t)((v >> rot) | (v << (8 - rot)));
    if (wmode == 3) { bm &= v; }
    for (int p = 0; p < 4; p++) {
        if (!(mask & (1 << p))) continue;
        uint8_t d;
        if (wmode == 1) { m->vram[p * 65536 + off] = m->latch[p]; continue; }
        if (wmode == 0) d = (m->gc[1] & (1 << p)) ? ((m->gc[0] & (1 << p)) ? 0xFF : 0) : v;
        else if (wmode == 2) d = (v & (1 << p)) ? 0xFF : 0;
        else d = (m->gc[0] & (1 << p)) ? 0xFF : 0;
        switch (func) {
        case 1: d &= m->latch[p]; break;
        case 2: d |= m->latch[p]; break;
        case 3: d ^= m->latch[p]; break;
        }
        d = (uint8_t)((d & bm) | (m->latch[p] & ~bm));
        m->vram[p * 65536 + off] = d;
    }
}

static void vga_dac_update(Machine *m, int i) {
    uint8_t r = m->dac[i][0] & 63, g = m->dac[i][1] & 63, b = m->dac[i][2] & 63;
    m->palette_rgba[i] = 0xFF000000u | ((uint32_t)((b << 2) | (b >> 4)) << 16) |
                         ((uint32_t)((g << 2) | (g >> 4)) << 8) | (uint32_t)((r << 2) | (r >> 4));
}

void vga_set_dac(Machine *m, int i, uint8_t r, uint8_t g, uint8_t b) {
    m->dac[i][0] = r; m->dac[i][1] = g; m->dac[i][2] = b;
    vga_dac_update(m, i);
}

static void vga_out(Machine *m, uint16_t port, uint8_t v) {
    switch (port) {
    case 0x3C0:
        if (!m->attr_flip) m->attr_idx = v;
        else { m->attr[m->attr_idx & 0x1F] = v; machine_logf(m, 3, "attr %02X = %02X\n", m->attr_idx & 0x1F, v); }
        m->attr_flip ^= 1;
        break;
    case 0x3C2: m->misc = v; break;
    case 0x3D8: m->cga_mode = v; break;
    case 0x3D9: m->cga_color = v; break;
    case 0x3C4: m->seq_idx = v & 7; break;
    case 0x3C5:
        m->seq[m->seq_idx] = v;
        if (m->seq_idx == 4) vga_update_mapping(m);
        break;
    case 0x3C6: m->dac_mask = v; break;
    case 0x3C7: m->dac_ridx = v; m->dac_rcomp = 0; m->dac_state = 0; break;
    case 0x3C8: m->stat_dac++; m->dac_widx = v; m->dac_wcomp = 0; m->dac_state = 3; break;
    case 0x3C9:
        m->dac[m->dac_widx][m->dac_wcomp] = v & 63;
        if (++m->dac_wcomp == 3) { vga_dac_update(m, m->dac_widx); m->dac_wcomp = 0; m->dac_widx++; }
        break;
    case 0x3CE: m->gc_idx = v & 15; break;
    case 0x3CF: m->gc[m->gc_idx] = v; break;
    case 0x3D4: case 0x3B4: m->crtc_idx = v & 31; break;
    case 0x3D5: case 0x3B5: m->crtc[m->crtc_idx] = v; if (m->crtc_idx == 0x0C && v != m->last_flip) { m->last_flip = v; m->flip_count++; machine_logf(m, 3, "flip %02X\n", v); } break;
    default: break;
    }
}

static uint8_t vga_in(Machine *m, uint16_t port) {
    switch (port) {
    case 0x3C0: return m->attr_idx;
    case 0x3C1: return m->attr[m->attr_idx & 0x1F];
    case 0x3C2: return 0x10;
    case 0x3C4: return m->seq_idx;
    case 0x3C5: return m->seq[m->seq_idx];
    case 0x3C6: return m->dac_mask;
    case 0x3C7: return m->dac_state;
    case 0x3C8: return m->dac_widx;
    case 0x3C9: {
        uint8_t v = m->dac[m->dac_ridx][m->dac_rcomp];
        if (++m->dac_rcomp == 3) { m->dac_rcomp = 0; m->dac_ridx++; }
        return v;
    }
    case 0x3CC: return m->misc;
    case 0x3CE: return m->gc_idx;
    case 0x3CF: return m->gc[m->gc_idx];
    case 0x3D4: return m->crtc_idx;
    case 0x3D5: return m->crtc[m->crtc_idx];
    case 0x3DA: case 0x3BA: {
        m->stat_3da++;
        m->attr_flip = 0;
        /* the vertical retrace comes at the monitor's refresh rate (70 Hz on
         * VGA), or at m->retrace_hz: the game waits for it once per frame
         * (Speed Fast; twice on Medium, three times on Slow), so this sets a
         * steady frame rate when the emulated CPU is fast enough */
        double frame = m->retrace_hz > 0 ? 1e6 / m->retrace_hz : VGA_FRAME_US;
        double now = now_us(m);
        double t = fmod(now, frame);
        uint8_t r = 0;
        int in_retrace = t >= frame - VGA_RETRACE_US;
        if (in_retrace) r |= 0x09;
        /* count the retraces the game sees: one per frame of its loops */
        if (in_retrace && !m->saw_retrace) m->retrace_count++;
        m->saw_retrace = in_retrace;
        /* A tight loop reading this port waits for the retrace to begin or
         * end. Instead of emulating every turn of the loop, let the CPU sleep
         * until the next change (saves host CPU time; the game sees the same). */
        if (m->cpu.icount - m->last_3da_ic < 64) m->poll_3da_run++; else m->poll_3da_run = 0;
        m->last_3da_ic = m->cpu.icount;
        if (m->poll_3da_run >= 16 && m->in_slice) {
            double wake = in_retrace ? now + (frame - t) : now + (frame - VGA_RETRACE_US - t);
            if (wake - now > 20.0) {
                m->idle_until = wake;
                m->idle_skipped_us += (uint64_t)(wake - now);
                m->cpu.halted = 1;   /* ends the CPU slice after this IN */
                m->poll_3da_run = 0;
            }
        }
        else {
            /* horizontal blanking toggles at 31.5 kHz */
            double h = fmod(now_us(m), 31.78);
            if (h > 25.4) r |= 0x01;
        }
        return r;
    }
    default: return 0xFF;
    }
}

/* ------------------------------------------------------------------ ports */
static uint8_t port_in(void *h, uint16_t port) {
    Machine *m = h;
    switch (port) {
    case 0x20: return m->pic_irr;
    case 0x21: return m->pic_imr;
    case 0x40: case 0x41: case 0x42: return pit_read(m, port - 0x40);
    case 0x60: return m->kb_data;
    case 0x61: {
        /* bit 4 toggles with refresh, bit 5 = timer 2 output */
        uint8_t v = m->port61 & 0x0F;
        if (fmod(now_us(m), 30.0) < 15.0) v |= 0x10;
        if (m->port61 & 1) {
            double per = pit_period_us(m, 2);
            if (fmod(now_us(m) - m->pit_start_us[2], per) < per / 2) v |= 0x20;
        }
        return v;
    }
    case 0x64: return 0x14;
    case 0x201: {
        m->joy_reads++;
        io_delay(m, 1.0); /* an ISA I/O read takes about a microsecond */
        uint8_t v = 0xF0;
        int cal = m->joy_autocal && m->joy_cal_step < 9;
        uint8_t btn = cal ? (uint8_t)m->joy_cal_btn : m->joy_buttons;
        for (int b = 0; b < 4; b++) if (btn & (1 << b)) v &= (uint8_t)~(0x10 << b);
        /* The one-shot timers are modelled in port reads rather than time, so
         * the game's counting loops give the same result at any CPU speed
         * (about 500 reads at centre, like a 386 on an ISA bus). */
        uint64_t reads = m->joy_reads - m->joy_reads_at_trigger;
        for (int a = 0; a < 4; a++) {
            float pos = m->joy_axis[a];
            if (cal && a == 0) pos = m->joy_cal_x;
            if (cal && a == 1) pos = m->joy_cal_y;
            if (pos < -1) pos = -1;
            if (pos > 1) pos = 1;
            if (a >= 2 && m->joy_axis[a] < -1.5f) continue; /* absent axis */
            uint64_t len = 20 + (uint64_t)((pos + 1.0f) * 500.0f);
            if (reads < len) v |= (uint8_t)(1 << a);
        }
        return v;
    }
    case 0x388: case 0x228: case 0x220: case 0x222: return opl_status(m);
    case 0x389: case 0x229: case 0x221: case 0x223: return 0xFF;
    case 0x226: case 0x22A: case 0x22C: case 0x22E: return 0xFF; /* no SB DSP */
    case 0x70: case 0x71: return 0;
    }
    if (port >= 0x3B0 && port <= 0x3DF) return vga_in(m, port);
    machine_logf(m, 2, "IN  %04X\n", port);
    return 0xFF;
}

static void port_out(void *h, uint16_t port, uint8_t v) {
    Machine *m = h;
    switch (port) {
    case 0x20:
        if (v & 0x10) { m->pic_icw_step = 1; m->pic_isr = 0; return; }
        if (v == 0x20) pic_eoi(m);
        else if ((v & 0xE0) == 0x60) { m->pic_isr &= (uint8_t)~(1 << (v & 7)); pic_update(m); }
        return;
    case 0x21:
        if (m->pic_icw_step) { if (++m->pic_icw_step > 3) m->pic_icw_step = 0; return; }
        m->pic_imr = v; pic_update(m); return;
    case 0x40: case 0x41: case 0x42: case 0x43: pit_write(m, port, v); return;
    case 0x61:
        opl_sync(m);
        m->port61 = v;
        m->spk_on = (v & 3) == 3;
        spk_update(m);
        machine_logf(m, 3, "spk61 %02X\n", v);
        return;
    case 0x201:
        m->joy_trigger_us = now_us(m); m->joy_triggers++; m->joy_reads_at_trigger = m->joy_reads;
        if (m->joy_triggers == 1) { m->joy_cal_t = m->time_us; m->joy_cal_trig = 1; }
        return;
    case 0x388: case 0x228: case 0x220: case 0x222: m->opl_index = v;
        return;
    case 0x389: case 0x229: case 0x221: case 0x223: opl_write_data(m, v); return;
    case 0x80: case 0xA0: case 0xA1: return;
    }
    if (port >= 0x3B0 && port <= 0x3DF) { vga_out(m, port, v); return; }
    if (port <= 0x0F || (port >= 0x81 && port <= 0x8F)) return; /* DMA */
    machine_logf(m, 2, "OUT %04X,%02X\n", port, v);
}

/* ------------------------------------------------------------------ input */
static void kbq_put(Machine *m, int scancode, int ext, int down);

void machine_key(Machine *m, int scancode, int ext, int down) {
    int code = scancode | (ext ? 0x100 : 0);
    int modifier = scancode == 0x2A || scancode == 0x36 || scancode == 0x1D || scancode == 0x38 || scancode == 0x3A || scancode == 0x45 || scancode == 0x46;
    if (down && !modifier) { m->typ_code = code; m->typ_next_us = m->time_us + m->typ_delay_us; }
    else if (!down && code == m->typ_code) m->typ_code = 0;
    kbq_put(m, scancode, ext, down);
}

static void kbq_put(Machine *m, int scancode, int ext, int down) {
    int n = 0;
    uint8_t codes[2];
    if (ext) codes[n++] = 0xE0;
    codes[n++] = (uint8_t)(scancode | (down ? 0 : 0x80));
    for (int i = 0; i < n; i++) {
        if (((m->kbq_tail + 1) & 255) == m->kbq_head) return;
        m->kbq[m->kbq_tail] = codes[i];
        m->kbq_tail = (m->kbq_tail + 1) & 255;
    }
}

/* SWOTL keeps its own cursor and only uses the driver's position deltas, so
 * the driver position is not clamped to the screen: clamping would make the
 * two drift apart at the edges. */
static void mouse_clip(Machine *m) {
    if (m->mouse_x < -30000) m->mouse_x = -30000;
    if (m->mouse_x > 30000) m->mouse_x = 30000;
    if (m->mouse_y < -30000) m->mouse_y = -30000;
    if (m->mouse_y > 30000) m->mouse_y = 30000;
}
void machine_mouse_move(Machine *m, int dx, int dy) {
    m->mouse_x += dx; m->mouse_y += dy;
    m->mouse_mickey_x += dx * 2; m->mouse_mickey_y += dy * 2;
    mouse_clip(m);
}
void machine_mouse_abs(Machine *m, double fx, double fy) {
    int nx = m->mouse_minx + (int)(fx * (m->mouse_maxx - m->mouse_minx + 1));
    int ny = m->mouse_miny + (int)(fy * (m->mouse_maxy - m->mouse_miny + 1));
    m->mouse_mickey_x += (nx - m->mouse_x) * 2; m->mouse_mickey_y += (ny - m->mouse_y) * 2;
    m->mouse_x = nx; m->mouse_y = ny;
    mouse_clip(m);
}
/* Start-up (adapter menu, logo, title screen) at the speed of an old PC:
 * from the start of the program until the main menu first asks for the
 * mouse. Call before the first machine_run. */
void machine_set_intro(Machine *m, double ips) {
    m->intro_ips = ips;
    if (ips <= 0 || m->intro_phase) return;
    m->intro_phase = 1;
    m->saved_ips = m->ips; m->saved_retrace_hz = m->retrace_hz;
    m->ips = ips; m->retrace_hz = 0;
}

void machine_end_intro(Machine *m) {
    if (m->intro_phase != 1) return;
    m->intro_phase = 2;
    m->ips = m->saved_ips; m->retrace_hz = m->saved_retrace_hz;
}

void machine_intro_event(Machine *m, int ev) {
    if (ev == 0) {
        m->mode_sets++;
        /* With the adapter on its command line (BLADE VGA) the game skips
         * its adapter menu, but also the Image Works logo and the title
         * screen (main: `if (argc == 1)` at 01D1:0C44). Make that test see
         * one argument more, so the start-up stays as it was. */
        if (m->mode_sets == 1 && !m->cpu.watch2_lin) {
            /* where a flying spell hits: the call of the damage routine at 01D1:4862 */
            static const uint8_t pat[] = {0x26, 0x8B, 0x47, 0x2F, 0x05, 0x04, 0x00, 0x50, 0x26, 0xFF, 0x77, 0x2D, 0x26, 0xFF, 0x77, 0x2B, 0xE8};
            for (uint32_t a = 0x500; a + sizeof pat < 0xA0000; a++)
                if (m->mem[a] == 0x26 && !memcmp(m->mem + a, pat, sizeof pat)) { m->cpu.watch2_lin = a + 16; machine_logf(m, 1, "spell hits at %05X\n", a + 16); break; }
        }
        if (m->adapter_given && m->mode_sets == 1) {
            static const uint8_t pat[] = {0x83, 0x7E, 0x04, 0x01, 0x75, 0x23, 0xB8, 0xC8, 0x00, 0x50};
            for (uint32_t a = 0x500; a + sizeof pat < 0xA0000; a++)
                if (m->mem[a] == 0x83 && !memcmp(m->mem + a, pat, sizeof pat)) { m->mem[a + 3] = 0x02; machine_logf(m, 1, "start-up kept (argc test at %05X)\n", a); break; }
        }
        return;
    }
    /* the main menu (after the adapter menu) asks for the mouse: from now on
     * the title screen is over, whatever the start-up speed */
    int sets = m->adapter_given ? 1 : 2;   /* without the adapter menu, one mode set less */
    if (!m->cpu.hook_lin[0] && m->game_ds) menu_patch(m);   /* the game's data segment is known now */
    if (m->mode_sets >= sets) m->menu_reached = 1;
    if (m->intro_phase == 1 && m->mode_sets >= sets) {
        /* the main menu (after the adapter menu) asks for the mouse */
        machine_end_intro(m);
        m->main_menu = 1;   /* the first main menu: the music goes on */
        machine_logf(m, 1, "intro ends (main menu)\n");
    }
}

/* the buttons as the game may see them now (see mouse_click_once) */
int machine_mouse_visible(Machine *m) {
    if (!m->mouse_click_once) return m->mouse_phys;
    for (int b = 0; b < 3; b++) {
        int bit = 1 << b;
        if (!(m->mouse_shown_btn & bit)) continue;
        if (!m->mouse_seen[b]) { m->mouse_seen[b] = 1; m->mouse_seen_ic[b] = m->cpu.icount; m->mouse_seen_frame[b] = m->retrace_count; m->mouse_seen_dos[b] = m->dos_calls; continue; }
        /* hide the press once the game has acted on it: at the next frame
         * (its menu loops wait for the retrace once per frame), when it
         * goes to DOS after seeing the click (to list or load files for the
         * next menu), or after about a frame's worth of instructions at the
         * speed of an old PC */
        if (m->retrace_count != m->mouse_seen_frame[b] || m->dos_calls != m->mouse_seen_dos[b] ||
            m->cpu.icount - m->mouse_seen_ic[b] >= 40000) m->mouse_shown_btn &= ~bit;
    }
    return m->mouse_shown_btn;
}

void machine_mouse_buttons(Machine *m, int buttons) {
    for (int b = 0; b < 3; b++) {
        int bit = 1 << b;
        if ((buttons & bit) && !(m->mouse_phys & bit)) { m->mouse_shown_btn |= bit; m->mouse_seen[b] = 0; }
        if (!(buttons & bit)) m->mouse_shown_btn &= ~bit;
    }
    m->mouse_phys = buttons;
    for (int b = 0; b < 3; b++) {
        int was = (m->mouse_buttons >> b) & 1, now = (buttons >> b) & 1;
        if (!was && now) { m->mouse_press_cnt[b]++; m->mouse_press_x[b] = m->mouse_x; m->mouse_press_y[b] = m->mouse_y; }
        if (was && !now) { m->mouse_rel_cnt[b]++; m->mouse_rel_x[b] = m->mouse_x; m->mouse_rel_y[b] = m->mouse_y; }
    }
    m->mouse_buttons = buttons;
}
void machine_joystick(Machine *m, float x, float y, float x2, float y2, int buttons) {
    m->joy_axis[0] = x; m->joy_axis[1] = y; m->joy_axis[2] = x2; m->joy_axis[3] = y2;
    m->joy_buttons = (uint8_t)buttons;
}

/* ------------------------------------------------------------------ render */
static const uint8_t font8x8[256][8] = {
#include "font8x8.inc"
};

/* ---- lightning, as in the Amiga version ----
 * Flashes come in bursts of 2 to 4, each 40 - 70 ms with 50 - 120 ms between
 * them (measured from a recording of the Amiga version); between bursts a
 * random pause. Only while the sky is visible (outside, not in menus).
 * Returns 1 while a flash is on. */
static double ltn_rand(Machine *m) {
    m->ltn_seed = m->ltn_seed * 1103515245u + 12345u;
    return ((m->ltn_seed >> 8) & 0xFFFF) / 65536.0;
}
/* Distance from the knight to Murk, in steps along the paths of the world
 * (through the gates), read from the game's own data (DS = the game's data
 * segment):
 *   06F4  16 paths x 16 places, 4 bytes each; a place with (v & 0xC0) == 0x80
 *         is a gate to path v >> 12, place (v >> 8) & 15
 *   00F5  the knight's path, 00F7 his position on it (160 per place)
 *   01DF  Murk's path, 01E1 his place on it (he moves one place at a time)
 * Returns -1 when the values are not those of the game world. */
static int murk_distance(Machine *m) {
    if (!m->game_ds) return -1;
    const uint8_t *d = m->mem + ((uint32_t)m->game_ds << 4);
    #define W16(o) ((int)(d[(o)] | (d[(o) + 1] << 8)))
    int pp = W16(0xF5), ppos = W16(0xF7), mp = W16(0x1DF), ms = W16(0x1E1);
    if (pp < 0 || pp > 15 || ppos < 0 || ppos >= 16 * 160 || mp < 0 || mp > 15 || ms < 0 || ms > 15) return -1;
    int start = pp * 16 + ppos / 160, goal = mp * 16 + ms;
    int8_t dist[256]; uint8_t q[256]; int qh = 0, qt = 0;
    memset(dist, -1, sizeof dist);
    dist[start] = 0; q[qt++] = (uint8_t)start;
    while (qh < qt) {
        int n = q[qh++];
        if (n == goal) return dist[n];
        int p = n >> 4, sgm = n & 15, nb[3], k = 0;
        if (sgm > 0) nb[k++] = n - 1;
        if (sgm < 15) nb[k++] = n + 1;
        int v = W16(0x6F4 + p * 64 + sgm * 4);
        if ((v & 0xC0) == 0x80) nb[k++] = ((v >> 12) & 15) * 16 + ((v >> 8) & 15);
        for (int i = 0; i < k; i++)
            if (dist[nb[i]] < 0) { dist[nb[i]] = (int8_t)(dist[n] + 1 > 120 ? 120 : dist[n] + 1); q[qt++] = (uint8_t)nb[i]; }
    }
    #undef W16
    return 99;
}

static int lightning_update(Machine *m) {
    if (!m->lightning || !m->menu_reached) return 0;   /* not on the title screen */
    double t = m->time_us / 1000.0; /* ms */
    if (!m->ltn_seed) m->ltn_seed = (uint32_t)(m->clock_base) | 1;
    if (t - m->murk_check_t > 500 || t < m->murk_check_t) { m->murk_dist = murk_distance(m); m->murk_check_t = t; }
    /* pause between bursts: as set, and shorter while Murk comes near */
    double lo = m->ltn_pause_lo, hi = m->ltn_pause_hi;
    if (m->ltn_murk && m->murk_dist >= 0) {
        if (m->murk_dist <= 1)      { lo = 700;  hi = 2000; }
        else if (m->murk_dist <= 3) { lo = 1500; hi = 4500; }
        else if (m->murk_dist <= 6) { lo = lo / 2; hi = hi / 2; }
        if (hi < lo) hi = lo;
    }
    if (m->ltn_next == 0) m->ltn_next = t + lo + ltn_rand(m) * (hi - lo);
    if (m->ltn_next > t + hi) m->ltn_next = t + lo + ltn_rand(m) * (hi - lo); /* Murk came near */
    if (!m->sky_visible) {
        /* no sky: nothing to light; do not save up flashes */
        if (t > m->ltn_next && !m->ltn_left) m->ltn_next = t + 1000 + ltn_rand(m) * 2000;
        return 0;
    }
    if (!m->ltn_left && t >= m->ltn_next) {   /* new burst */
        m->ltn_left = 2 + (int)(ltn_rand(m) * 3); m->ltn_bursts++;
        /* thunder: the nearer Murk, the sooner, louder and sharper */
        /* each distance has its own thunders, one chosen at random */
        static const int far[4] = {SFX_THUNDER_FAR, SFX_THUNDER_FAR2, SFX_THUNDER_AMIGA_FAR, SFX_THUNDER_AMIGA_FAR2};
        /* near and overhead: only the Amiga-style thunders (the older ones,
         * SFX_THUNDER_NEAR / CLOSE and their 2, sounded like an instrument
         * next to them and are no longer used) */
        int d = m->murk_dist, r = (int)(ltn_rand(m) * 12);
        if (d >= 0 && d <= 2)      { m->thunder_kind = r & 1 ? SFX_THUNDER_AMIGA_CLOSE2 : SFX_THUNDER_AMIGA_CLOSE; m->thunder_quiet = 0; m->thunder_at = t + ltn_rand(m) * 80; }
        else if (d >= 0 && d <= 5) { m->thunder_kind = r & 1 ? SFX_THUNDER_AMIGA_NEAR2 : SFX_THUNDER_AMIGA_NEAR;  m->thunder_quiet = 0; m->thunder_at = t + 150 + ltn_rand(m) * 250; }
        else if (d >= 0 && d <= 8) { m->thunder_kind = far[r % 4];   m->thunder_quiet = 2; m->thunder_at = t + 600 + ltn_rand(m) * 600; }
        else                       { m->thunder_kind = far[r % 2];   m->thunder_quiet = 6; m->thunder_at = t + 1200 + ltn_rand(m) * 1000; } /* only A and A2 */
    }
    if (m->ltn_left && t >= m->ltn_next) {
        if (t < m->ltn_on_until) return 1;
        if (m->ltn_on_until > m->ltn_next) {   /* a flash has just ended */
            m->ltn_left--;
            if (m->ltn_left) m->ltn_next = t + 50 + ltn_rand(m) * 70;
            else m->ltn_next = t + lo + ltn_rand(m) * (hi - lo);
            return 0;
        }
        m->ltn_on_until = t + 40 + ltn_rand(m) * 30;  /* start a flash */
        return 1;
    }
    return 0;
}

/* ---- colours per area, as in the Amiga version (VGA only) ----
 * The night sky of the DOS version has four colours: dark blue, cyan, light
 * cyan and white. With a VGA card chosen, these are replaced by one of the
 * palettes of the Amiga version, chosen by the path the knight walks on; when
 * he goes through a gate onto another path, the sky blends into the new
 * colours in half a second. Only while the sky is visible (outside). */
static const uint8_t area_palettes[AREA_PALETTES][4][3] = {
    {{0, 0, 170}, {0, 170, 170}, {85, 255, 255}, {255, 255, 255}},             /* dos: the original */
    {{101, 145, 189}, {137, 181, 225}, {212, 250, 255}, {253, 253, 252}},     /* grey-blue (Amiga path 0) */
    {{146, 143, 103}, {183, 180, 140}, {254, 251, 211}, {253, 253, 252}},     /* sepia (Amiga path 13) */
    {{103, 143, 148}, {136, 177, 181}, {212, 247, 214}, {253, 253, 252}},     /* grey-green (Amiga path 11) */
    {{159, 76, 68}, {195, 114, 105}, {255, 186, 178}, {253, 253, 252}},      /* red (Amiga path 7) */
    {{109, 113, 194}, {143, 147, 229}, {216, 219, 255}, {253, 253, 252}},     /* lavender (Amiga path 1) */
    {{102, 141, 105}, {140, 177, 141}, {212, 247, 214}, {253, 253, 252}},     /* green (Amiga path 6) */
    {{136, 102, 137}, {171, 136, 171}, {239, 204, 239}, {237, 237, 237}},     /* mauve (Amiga path 12) */
    {{136, 102, 103}, {170, 136, 137}, {238, 203, 204}, {237, 237, 237}},     /* rose (Amiga path 2) */
    {{152, 112, 107}, {188, 148, 143}, {255, 219, 214}, {253, 253, 252}},     /* blush (Amiga path 10) */
};

/* which of the four sky colours (dark blue, cyan, light cyan, white) an RGB
 * colour is, or -1 */
static int sky_slot(int r, int g, int b) {
    if (r < 30 && g < 30 && b > 140 && b < 200) return 0;
    if (r < 30 && g > 140 && g < 200 && b > 140 && b < 200) return 1;
    if (r > 60 && r < 110 && g > 230 && b > 230) return 2;
    if (r > 230 && g > 230 && b > 230) return 3;
    return -1;
}

/* Ingredients as on the Amiga (VGA only). BACKDROP.POL block 1 (76 sprites
 * of 16x16: header 10 10 4C 1F, then per sprite a mask and four colour
 * planes of 32 bytes) lies unchanged in memory and the game draws from it.
 * In VGA the game's DAC turns the mandrake (sprites 17-20) almost white;
 * on the Amiga it is crimson. It gets colour 5, which the game shows as
 * red in VGA, for its inner part (blue and brown in EGA), and dark grey
 * for the outer parts. The sheet is found again when the game reloads
 * it. */
static const uint8_t sheet_hdr[4] = {0x10, 0x10, 0x4C, 0x1F};
/* The spikes that spring from the ground (TRICKS.POL block 2: 64x61, 7
 * frames, 1 bit per pixel; the game keeps it unpacked in memory): the last
 * frame is drawn 3 pixels higher than the frame before, so the fully grown
 * spikes float above the ground. Move it down. */
static void spikes_fix(Machine *m) {
    static const uint8_t hdr[4] = {0x40, 0x3D, 0x07, 0x11};
    enum { BPR = 8, H = 61, FR = BPR * H };
    uint8_t *mem = m->mem;
    uint32_t a = m->spikes_addr;
    if (!a || memcmp(mem + a, hdr, 4)) {
        if (m->spikes_scan-- > 0) return;
        m->spikes_scan = 35;
        a = 0;
        for (uint32_t i = 0x500; i + 4 + 7 * FR <= 0xA0000; i++) {
            if (mem[i] != 0x40 || memcmp(mem + i, hdr, 4)) continue;
            /* frame 3 (the spikes just coming up) is empty above row 41 */
            const uint8_t *f3 = mem + i + 4 + 3 * FR; int empty = 1;
            for (int k = 0; k < 41 * BPR && empty; k++) if (f3[k]) empty = 0;
            if (empty && (f3[41 * BPR] | f3[41 * BPR + 1] | f3[41 * BPR + 2] | f3[41 * BPR + 3] | f3[41 * BPR + 4] | f3[41 * BPR + 5] | f3[41 * BPR + 6] | f3[41 * BPR + 7])) { a = i; break; }
        }
        m->spikes_addr = a;
        if (!a) return;
    }
    uint8_t *f6 = mem + a + 4 + 6 * FR;
    if (!memcmp(f6, m->spikes_done, FR)) return;   /* already moved */
    memmove(f6 + 3 * BPR, f6, (H - 3) * BPR);
    memset(f6, 0, 3 * BPR);
    memcpy(m->spikes_done, f6, FR);
}

static void amiga_sprites(Machine *m) {
    if (!m->amiga_sprites || !m->menu_reached || !m->stat_dac) return;
    spikes_fix(m);
    uint8_t *mem = m->mem;
    uint32_t a = m->sheet_addr;
    if (!a || memcmp(mem + a, sheet_hdr, 4)) {
        if (m->sheet_scan-- > 0) return;
        m->sheet_scan = 35;
        a = 0;
        for (uint32_t i = 0x500; i + 4 + 76 * 160 <= 0xA0000; i++)
            if (mem[i] == 0x10 && !memcmp(mem + i, sheet_hdr, 4)) {
                /* sprite 41 (lightning bolt) is colour 14 everywhere: a check */
                const uint8_t *s = mem + i + 4 + 41 * 160;
                if (!memcmp(s, s + 96, 32) && !memcmp(s, s + 128, 32)) { a = i; break; }
            }
        m->sheet_addr = a;
        if (!a) return;
    }
    /* recolour from the original once each time the game has (re)loaded
     * the sheet: what is there differs from what was written last time */
    uint8_t *spr = mem + a + 4 + 17 * 160;
    if (!memcmp(spr, m->mandrake_done, sizeof m->mandrake_done)) return;
    for (int sp = 0; sp < 4; sp++) {
        uint8_t *s = spr + sp * 160;
        for (int i = 0; i < 32; i++) {
            uint8_t k = s[i], p0 = s[32 + i], p1 = s[64 + i], p2 = s[96 + i], p3 = s[128 + i];
            /* colours 1 and 6 (blue and brown in EGA: the inside of the
             * root) become red (5), the rest (the outer parts) dark grey (13) */
            uint8_t c1 = p0 & ~p1 & ~p2 & ~p3, c6 = ~p0 & p1 & p2 & ~p3;
            uint8_t red = k & (c1 | c6), grey = k & ~red;
            s[32 + i] = (p0 & ~k) | red | grey; s[64 + i] = p1 & ~k;
            s[96 + i] = (p2 & ~k) | red | grey; s[128 + i] = (p3 & ~k) | grey;
        }
    }
    memcpy(m->mandrake_done, spr, sizeof m->mandrake_done);
}

/* Murk's hell as on the Amiga (VGA, with area colours on). In VGA the game
 * draws it in EGA colours: dark red ground, flames of dark grey, brown and
 * yellow. The Amiga has a brown ground and red, orange and yellow flames. */
static int hades_slot(uint32_t c) {
    switch (c & 0xFFFFFF) {
    case 0x0000AA: return 0;   /* 170,0,0 (stored as ABGR) */
    case 0x555555: return 1;
    case 0x0055AA: return 2;
    case 0x55FFFF: return 3;
    }
    return -1;
}
static void hades_colours(Machine *m, uint32_t *pal) {
    static const uint32_t amiga[4] = {
        0xFF1D277Du,   /* ground 125,39,29 */
        0xFF0018FFu,   /* red flames 255,24,0 */
        0xFF0050FFu,   /* orange 255,80,0 */
        0xFF2CD5FFu,   /* yellow 255,213,44 */
    };
    if (!m->area_colours || !m->menu_reached || !m->stat_dac || !m->hades_visible) return;
    for (int i = 0; i < 16; i++) { int s = hades_slot(pal[i]); if (s >= 0) pal[i] = amiga[s]; }
}

/* The laboratory. Entered from the trade screen (to offer something of
 * value), the game draws it without setting its colours, so in VGA it keeps
 * the colours of the trade screen. BWE recognises the laboratory picture in
 * video memory and gives it the colours the game sets when you enter it from
 * your tower. */
int host_resolve(Machine *m, const char *dospath, char *out, size_t outsz, int *exists);
static const uint32_t lab_pal[16] = {   /* as the game sets them (RGB) */
    0x000000, 0x828200, 0x414120, 0xC3C3A2, 0xA2A282, 0x828261, 0x616141, 0x202000,
    0x414161, 0x202041, 0x000020, 0xA20000, 0x610000, 0xC38200, 0x2082E3, 0x61C3E3,
};
/* block `index` of a .POL file, unpacked (NULL if missing or too small) */
uint8_t *machine_pol_block(Machine *m, const char *dospath, int index, size_t want) {
    char host[1200]; int exists = 0;
    if (host_resolve(m, dospath, host, sizeof host, &exists) || !exists) return NULL;
    FILE *f = fopen(host, "rb"); if (!f) return NULL;
    static uint8_t in[131072]; size_t n = fread(in, 1, sizeof in, f); fclose(f);
    size_t p = 0;
    for (int blk = 0; p + 2 <= n; blk++) {
        size_t size = in[p] | (in[p + 1] << 8), o = 0; p += 2;
        if (!size) return NULL;
        uint8_t *out = malloc(size);
        if (!out) return NULL;
        while (o < size && p < n) {
            uint8_t b = in[p++]; size_t c = (b & 0x3F) ? (b & 0x3F) : 64;
            switch (b & 0xC0) {
            case 0x00: for (size_t i = 0; i < c && o < size && p < n; i++) out[o++] = in[p++]; break;
            case 0x40: for (size_t i = 0; i < c && o < size; i++) out[o++] = 0; break;
            case 0x80: for (size_t i = 0; i < c && o < size; i++) out[o++] = 0xFF; break;
            default: { size_t d = p < n ? in[p++] : 1; for (size_t i = 0; i < c && o < size; i++, o++) out[o] = o >= d ? out[o - d] : 0; }
            }
        }
        if (blk == index) {
            if (o < size || size < want) { free(out); return NULL; }
            return out;
        }
        free(out);
    }
    return NULL;
}

/* Full-screen pictures of the game recognised in video memory: at least 70%
 * of a sample of the bytes are those of the picture in its .POL file. */
static const struct { const char *file; int block, id; } screen_pics[SCREEN_PICS] = {
    {"\\EGA\\LAB.POL", 0, SCREEN_LAB},
    {"\\EGA\\MAP.POL", 0, SCREEN_MAP},
    {"\\EGA\\ARTEFACT.POL", 0, SCREEN_INVENTORY},
    {"\\EGA\\ARTEFACT.POL", 1, SCREEN_INVENTORY},
    {"\\EGA\\SCROLL.POL", 0, SCREEN_SCROLL},     /* menus and messages; 3 planes */
    {"\\EGA\\TRADE.POL", 0, SCREEN_TRADE},
    {"\\EGA\\CHOICE.POL", 0, SCREEN_TOWER},
};
static int screen_recognise(Machine *m, uint32_t start) {
    if (!m->screen_tried) {
        m->screen_tried = 1;
        for (int i = 0; i < SCREEN_PICS; i++) {
            m->screen_img[i] = machine_pol_block(m, screen_pics[i].file, screen_pics[i].block, 4 + 24000);
            m->screen_planes[i] = 4;
            if (m->screen_img[i] && screen_pics[i].id == SCREEN_SCROLL) m->screen_planes[i] = 3;
        }
    }
    for (int i = 0; i < SCREEN_PICS; i++) {
        const uint8_t *img = m->screen_img[i];
        if (!img) continue;
        img += 4;
        int same = 0, total = 0;
        for (int p = 0; p < 4; p++)
            for (int o = 0; o < 8000; o += 7, total++)
                same += m->vram[p * 65536 + ((start + o) & 0xFFFF)] == (p < m->screen_planes[i] ? img[p * 8000 + o] : 0);
        if (same * 10 >= total * 7) { m->screen_pic = i; return screen_pics[i].id; }
    }
    return SCREEN_OTHER;
}

int machine_screen(Machine *m) { return m->screen; }
uint32_t machine_area_rgb(Machine *m, int path, int slot) {
    int a = m->area_colours && m->stat_dac && path >= 0 && path < 16 ? m->area_of_path[path] : AREA_DOS;
    if (a < 0 || a >= AREA_PALETTES) a = AREA_DOS;
    const uint8_t *c = area_palettes[a][slot & 3];
    return ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
}
int machine_menu_screen(Machine *m) {
    int s = m->screen;
    return s == SCREEN_SCROLL || s == SCREEN_MAP || s == SCREEN_INVENTORY || s == SCREEN_LAB || s == SCREEN_TRADE;
}

static void lab_colours(Machine *m, uint32_t *pal) {
    if (!m->stat_dac || !m->menu_reached || m->screen != SCREEN_LAB) return;
    int diff = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t c = pal[i] & 0xFFFFFF, want = lab_pal[i];
        uint32_t abgr = ((want & 0xFF) << 16) | (want & 0xFF00) | ((want >> 16) & 0xFF);
        diff += c != abgr;
    }
    if (diff < 8) return;   /* its own colours (perhaps with an effect) */
    for (int i = 0; i < 16; i++) {
        uint32_t want = lab_pal[i];
        pal[i] = 0xFF000000u | ((want & 0xFF) << 16) | (want & 0xFF00) | ((want >> 16) & 0xFF);
    }
}

static void area_colours(Machine *m, uint32_t *pal) {
    if (!m->area_colours || !m->menu_reached || !m->stat_dac || !m->sky_visible || !m->game_ds) { m->area_cur = -1; return; }
    const uint8_t *d = m->mem + ((uint32_t)m->game_ds << 4);
    int path = d[0xF5] | (d[0xF6] << 8);
    /* path 17 is Murk's hell: the sky is still shown for a moment on the
     * way there, in the colours of the path he caught you on */
    int want = path >= 0 && path < 16 ? m->area_of_path[path] : (m->area_cur >= 0 ? m->area_cur : m->area_of_path[0]);
    if (want < 0 || want >= AREA_PALETTES) want = 0;
    double t = m->time_us / 1000.0;
    if (m->area_cur < 0) { m->area_cur = m->area_from = want; m->area_t0 = t - 1e6; }
    else if (want != m->area_cur) {
        /* start a blend from the colours shown now */
        double k = (t - m->area_t0) / 500.0; if (k > 1) k = 1;
        for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++)
            m->area_mix[i][c] = (float)(area_palettes[m->area_from][i][c] * (1 - k) + area_palettes[m->area_cur][i][c] * k);
        m->area_from = -1; m->area_cur = want; m->area_t0 = t;
    }
    double k = (t - m->area_t0) / 500.0; if (k > 1) k = 1;
    float col[4][3];
    for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++) {
        float from = m->area_from >= 0 ? area_palettes[m->area_from][i][c] : m->area_mix[i][c];
        col[i][c] = (float)(from * (1 - k) + area_palettes[m->area_cur][i][c] * k);
    }
    if (k >= 1) m->area_from = m->area_cur;
    /* replace the four sky colours wherever they are in the palette */
    for (int i = 0; i < 16; i++) {
        int r = pal[i] & 255, g = (pal[i] >> 8) & 255, b = (pal[i] >> 16) & 255, slot = sky_slot(r, g, b);
        /* The DOS game's own storm when Murk is near: every half second it
         * makes colour 1 (light cyan: clouds and the moon) white or dark
         * blue, so the moon turns into a white or blue disc. Without
         * murk_storm colour 1 stays light cyan; the lightning remains. */
        if (i == 1 && !m->murk_storm && (slot == 3 || slot == 0)) slot = 2;
        if (slot < 0) continue;
        pal[i] = 0xFF000000u | ((uint32_t)(col[slot][2] + 0.5f) << 16) | ((uint32_t)(col[slot][1] + 0.5f) << 8) | (uint32_t)(col[slot][0] + 0.5f);
    }
}

/* where the knight and Murk are (for the frontend's position display);
 * returns 0 when unknown */
int machine_position(Machine *m, int *path, int *place, int *murk_path, int *murk_place, int *murk_dist) {
    if (!m->game_ds || !m->menu_reached) return 0;
    const uint8_t *d = m->mem + ((uint32_t)m->game_ds << 4);
    *path = d[0xF5] | (d[0xF6] << 8);
    *place = (d[0xF7] | (d[0xF8] << 8)) / 160;
    *murk_path = d[0x1DF] | (d[0x1E0] << 8);
    *murk_place = d[0x1E1] | (d[0x1E2] << 8);
    *murk_dist = murk_distance(m);
    return *path >= 0 && *path < 16;
}

int machine_render(Machine *m, uint32_t *rgba, int *w, int *h) {
    if (m->journal && machine_journal_render(m, rgba)) { *w = 320; *h = 200; return 1; }
    if (m->vmode == 0x13) {
        *w = 320; *h = 200;
        if (!m->planar) {
            const uint8_t *src = m->mem + 0xA0000;
            for (int i = 0; i < 64000; i++) rgba[i] = m->palette_rgba[src[i] & m->dac_mask];
        } else {
            uint32_t start = ((uint32_t)m->crtc[0x0C] << 8) | m->crtc[0x0D];
            uint32_t stride = (uint32_t)m->crtc[0x13] * 2;
            if (!stride) stride = 80;
            int lines = (m->crtc[9] & 0x1F) ? 200 : 400;
            *h = lines;
            for (int y = 0; y < lines; y++)
                for (int x = 0; x < 320; x++) {
                    uint32_t off = (start + y * stride + (x >> 2)) & 0xFFFF;
                    rgba[y * 320 + x] = m->palette_rgba[m->vram[(x & 3) * 65536 + off] & m->dac_mask];
                }
        }
        return 1;
    }
    if (m->vmode == 0x04 || m->vmode == 0x05) {
        /* CGA 320x200x4: two interleaved banks at B800:0000 / B800:2000 */
        static const uint8_t cgapal[16][3] = {
            {0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},
            {85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}};
        int sel = m->cga_color, hi = (sel & 0x10) ? 8 : 0, map[4];
        map[0] = sel & 15;
        if (m->vmode == 0x05 || (m->cga_mode & 0x04)) { map[1] = 3 + hi; map[2] = 4 + hi; map[3] = 7 + hi; }
        else if (sel & 0x20) { map[1] = 3 + hi; map[2] = 5 + hi; map[3] = 7 + hi; }
        else { map[1] = 2 + hi; map[2] = 4 + hi; map[3] = 6 + hi; }
        uint32_t pc[4];
        for (int i = 0; i < 4; i++) pc[i] = 0xFF000000u | ((uint32_t)cgapal[map[i]][2] << 16) | ((uint32_t)cgapal[map[i]][1] << 8) | cgapal[map[i]][0];
        *w = 320; *h = 200;
        for (int y = 0; y < 200; y++) {
            const uint8_t *row = m->mem + 0xB8000 + (y & 1) * 0x2000 + (y >> 1) * 80;
            for (int x = 0; x < 320; x++) rgba[y * 320 + x] = pc[(row[x >> 2] >> (6 - 2 * (x & 3))) & 3];
        }
        return 1;
    }
    if (m->vmode == 0x0D || m->vmode == 0x0E || m->vmode == 0x10 || m->vmode == 0x12) {
        int W = m->vmode == 0x0D ? 320 : 640;
        int H = m->vmode == 0x12 ? 480 : (m->vmode == 0x10 ? 350 : 200);
        *w = W; *h = H;
        uint32_t start = ((uint32_t)m->crtc[0x0C] << 8) | m->crtc[0x0D];
        uint32_t stride = W / 8;
        /* first the colour numbers (and how often each is in the upper part),
         * so that the screen can be recognised before it gets its colours */
        int cnt[16] = {0};
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint32_t off = (start + y * stride + (x >> 3)) & 0xFFFF;
                int bit = 7 - (x & 7), ci = 0;
                for (int p = 0; p < 4; p++) ci |= ((m->vram[p * 65536 + off] >> bit) & 1) << p;
                if (y < 120) cnt[ci]++;
                rgba[y * W + x] = (uint32_t)ci;
            }
        /* Outside, the upper part shows the night sky: dark blue and cyan
         * each cover part of it, however much foreground there is (light
         * cyan too, except in the storm when Murk is near: the game then
         * swaps the sky colours and light cyan is gone). Menus and the map
         * have no dark blue (their white comes from the scrolls). Classified by colour (the game's own palette,
         * before area colours or lightning change it); held for a few frames
         * so that a screen being drawn does not switch it off. */
        int slot_cnt[4] = {0}, slot_ci[4] = {-1, -1, -1, -1};
        for (int i = 0; i < 16; i++) {
            uint32_t c = m->palette_rgba[m->attr[i] & 0x3F];
            int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, slot = sky_slot(r, g, b);
            if (slot < 0) continue;
            slot_cnt[slot] += cnt[i];
            if (slot_ci[slot] < 0 || cnt[i] > cnt[slot_ci[slot]]) slot_ci[slot] = i;
        }
        int outside = W == 320 && m->vmode == 0x0D && slot_cnt[0] >= 300 && slot_cnt[1] >= 300;
        /* a screen with much colour other than sky (a tower inside) is not
         * the sky being redrawn: no holding */
        int other_sky = 0;
        for (int i = 0; i < 16; i++) {
            uint32_t c = m->palette_rgba[m->attr[i] & 0x3F];
            if ((c & 0xFFFFFF) && sky_slot(c & 255, (c >> 8) & 255, (c >> 16) & 255) < 0) other_sky += cnt[i];
        }
        if (outside) m->sky_hold = 6;
        else if (m->sky_hold > 0) m->sky_hold = other_sky > 1500 ? 0 : m->sky_hold - 1;
        m->sky_visible = outside || m->sky_hold > 0;
        if (outside) m->sky_flash_ci = slot_ci[1];   /* lightning lights the cyan */
        /* Murk's hell: lots of dark red, flames of dark grey, brown and
         * yellow, and nothing else in colour (menus have white scrolls) */
        int hs[4] = {0}, other = 0;
        for (int i = 0; i < 16; i++) {
            uint32_t c = m->palette_rgba[m->attr[i] & 0x3F];
            int s = hades_slot(c);
            if (s >= 0) hs[s] += cnt[i];
            else if (c & 0xFFFFFF) other += cnt[i];
        }
        m->hades_visible = W == 320 && m->vmode == 0x0D && !outside && hs[0] >= 3000 && hs[1] + hs[2] >= 300 && other < 50;
        m->screen = W == 320 && m->vmode == 0x0D && !outside ? screen_recognise(m, start) : SCREEN_OTHER;
        /* back in the world (or another screen) for a second: the menu is
         * over. Not at once: after Esc the world can still show for a few
         * frames before the game draws its menu */
        if (m->screen == SCREEN_SCROLL) m->menu_left_us = 0;
        else if (!m->menu_left_us) m->menu_left_us = m->time_us;
        else if (m->time_us - m->menu_left_us > 1e6) m->main_menu = 0;
        music_update(m);
        /* the journal's map: the places the knight has been */
        if (outside && m->game_ds && m->menu_reached && m->map_log) {
            const uint8_t *d = m->mem + ((uint32_t)m->game_ds << 4);
            int p = d[0xF5] | (d[0xF6] << 8), x = (int16_t)(d[0x10B] | (d[0x10C] << 8));
            if (p >= 0 && p < 16 && x >= 0 && x < 16 * 320) m->visited[p] |= (uint16_t)(1u << (x / 320));
        }
        uint32_t pal[16];
        for (int i = 0; i < 16; i++) pal[i] = m->palette_rgba[m->attr[i] & 0x3F];
        if (m->vmode == 0x0D) { area_colours(m, pal); hades_colours(m, pal); lab_colours(m, pal); amiga_sprites(m); }
        int flash = m->vmode == 0x0D && lightning_update(m);
        /* the Amiga's lightning: the second darkest of the four sky colours
         * turns white */
        if (flash && m->sky_flash_ci >= 0) pal[m->sky_flash_ci] = 0xFFF1F1F1u;
        for (int i = 0; i < W * H; i++) rgba[i] = pal[rgba[i] & 15];
        return 1;
    }
    /* text mode 80x25 rendered with 8x8 font -> 640x200 */
    *w = 640; *h = 200;
    static const uint8_t ega[16][3] = {
        {0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
        {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}};
    for (int row = 0; row < 25; row++)
        for (int col = 0; col < 80; col++) {
            uint8_t ch = m->mem[0xB8000 + (row * 80 + col) * 2];
            uint8_t at = m->mem[0xB8000 + (row * 80 + col) * 2 + 1];
            for (int yy = 0; yy < 8; yy++) {
                uint8_t bits = font8x8[ch][yy];
                for (int xx = 0; xx < 8; xx++) {
                    int ci = (bits & (0x80 >> xx)) ? (at & 15) : (at >> 4) & 7;
                    uint32_t col32 = 0xFF000000u | ((uint32_t)(ega[ci][2] * 4) << 16) | ((uint32_t)(ega[ci][1] * 4) << 8) | (uint32_t)(ega[ci][0] * 4);
                    rgba[(row * 8 + yy) * 640 + col * 8 + xx] = col32;
                }
            }
        }
    return 1;
}

const uint8_t *machine_font8x8(void) { return &font8x8[0][0]; }

int machine_mouse_active(Machine *m) { return m->time_us - m->mouse_last_poll_us < 300000.0; }

/* ------------------------------------------------------------------ run */
/* The game asks to centre the stick, then upper-left, then lower-right, each
 * confirmed with the fire button. Answer that automatically, paced by the
 * game's own joystick polling. */
static void joy_autocal_update(Machine *m) {
    static const float tx[3] = {0, -1, 1}, ty[3] = {0, -1, 1};
    if (!m->joy_autocal || m->joy_cal_step >= 9 || !m->joy_triggers) return;
    int target = m->joy_cal_step / 3, phase = m->joy_cal_step % 3;
    double el = m->time_us - m->joy_cal_t;
    uint64_t polls = m->joy_triggers - m->joy_cal_trig;
    m->joy_cal_x = tx[target]; m->joy_cal_y = ty[target];
    int advance = 0;
    if (phase == 0) { m->joy_cal_btn = 0; advance = polls >= 8 && el > 300000; }
    else if (phase == 1) { m->joy_cal_btn = 1; advance = polls >= 4 && el > 150000; }
    else { m->joy_cal_btn = 0; advance = polls >= 8 && el > 400000; }
    if (advance) {
        m->joy_cal_step++; m->joy_cal_t = m->time_us; m->joy_cal_trig = m->joy_triggers;
        if (m->joy_cal_step == 9) machine_logf(m, 0, "joystick calibration answered automatically\n");
    }
}

static void service_events(Machine *m) {
    joy_autocal_update(m);
    /* typematic: repeat the held key at the BIOS rate (default 10.9/s after
     * 500 ms) instead of the host's, so keyboard flying feels as in 1991 */
    if (m->typ_code && m->time_us >= m->typ_next_us) {
        int queued = (m->kbq_tail - m->kbq_head) & 255;
        if (queued < 4) kbq_put(m, m->typ_code & 0xFF, (m->typ_code & 0x100) != 0, 1);
        m->typ_next_us += 1e6 / m->typ_rate_hz;
        if (m->typ_next_us < m->time_us) m->typ_next_us = m->time_us + 1e6 / m->typ_rate_hz;
    }
    while (m->time_us >= m->next_irq0_us) {
        if (m->pic_irr & 1) { m->lost_ticks++; machine_logf(m, 2, "lost timer tick at %04X:%04X\n", m->cpu.s[CS], m->cpu.ip); }
        m->ticks_raised++;
        pic_raise(m, 0);
        m->next_irq0_us += pit_period_us(m, 0);
    }
    if (m->kbq_head != m->kbq_tail && m->time_us >= m->kb_next_us &&
        !(m->pic_irr & 2) && !(m->pic_isr & 2)) {
        m->kb_data = m->kbq[m->kbq_head];
        m->kbq_head = (m->kbq_head + 1) & 255;
        pic_raise(m, 1);
        m->kb_next_us = m->time_us + 1000.0;
    }
}

void machine_run(Machine *m, double us) {
    double end = m->time_us + us;
    CPU *c = &m->cpu;
    while (m->time_us < end && !m->exited) {
        service_events(m);
        deliver_irq(m);
        double next = end;
        if (m->next_irq0_us < next) next = m->next_irq0_us;
        if (m->kbq_head != m->kbq_tail && m->kb_next_us < next && m->kb_next_us > m->time_us) next = m->kb_next_us;
        if (!c->halted) m->idle_until = 0; /* woken early by an interrupt */
        if (c->halted && m->idle_until > 0) {
            /* sleeping through a retrace wait loop: wake at idle_until (or
             * earlier for an interrupt, which deliver_irq handles) */
            double w = m->idle_until < next ? m->idle_until : next;
            if (w > m->time_us) m->time_us = w;
            if (m->time_us >= m->idle_until) { m->idle_until = 0; c->halted = 0; }
            continue;
        }
        if (c->halted) {
            if (!(c->fl & F_IF)) { machine_logf(m, 0, "CPU halted with interrupts disabled at %04X:%04X\n", c->s[CS], c->ip); m->exited = 1; break; }
            m->time_us = next > m->time_us ? next : m->time_us + 1;
            continue;
        }
        double span = next - m->time_us;
        int n = (int)(span * m->ips);
        if (n < 16) n = 16;
        if (n > 4000) n = 4000;
        m->slice_t0 = m->time_us; m->slice_ic0 = c->icount; m->in_slice = 1;
        m->slice_deadline = next;
        cpu_run(c, n);
        m->time_us = now_us(m);
        m->in_slice = 0;
        if (c->fault) { c->fault = 0; }
    }
    sfx_poll(m);
    music_update(m);
    opl_sync(m);
    /* find the VGA driver's frame-present routine (RTSVGA.OVL) to count frames */
    if (m->time_us - m->sig_scan_us > 1e6) {
        static const uint8_t sig[] = {0x55, 0x8B, 0xEC, 0x1E, 0x2E, 0x8C, 0x1E, 0x0C, 0x33, 0x2E, 0xC7, 0x06, 0x0E, 0x33, 0x00, 0x00, 0x56, 0x57, 0xFC};
        m->sig_scan_us = m->time_us;
        uint32_t w = m->cpu.watch_lin;
        if (!w || memcmp(m->mem + w, sig, sizeof sig)) {
            m->cpu.watch_lin = 0;
            for (uint32_t a = 0x500; a < 0xA0000 - sizeof sig; a++)
                if (m->mem[a] == 0x55 && !memcmp(m->mem + a, sig, sizeof sig)) { m->cpu.watch_lin = a; break; }
        }
    }
}

uint64_t machine_frames(Machine *m) { return m->cpu.watch_hits; }

int machine_in_3d(Machine *m) {
    if (m->cpu.watch_hits != m->frames_seen) { m->frames_seen = m->cpu.watch_hits; m->last_frame_us = m->time_us; }
    return m->frames_seen > 0 && m->time_us - m->last_frame_us < 500000.0;
}

/* ------------------------------------------------------------------ create */
static const uint8_t vga_default_16[16][3] = {
    {0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
    {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}};

void vga_set_mode(Machine *m, int mode, int clear) {
    m->vmode = mode & 0x7F;
    m->cga_color = (m->vmode == 4 || m->vmode == 5) ? 0x30 : 0;
    m->cga_mode = 0;
    if (clear && m->vmode < 7) memset(m->mem + 0xB8000, 0, 0x4000);
    memset(m->seq, 0, sizeof m->seq);
    memset(m->gc, 0, sizeof m->gc);
    m->seq[2] = 0x0F;
    m->seq[4] = (m->vmode == 0x13) ? 0x0E : 0x06;
    m->gc[5] = (m->vmode == 0x13) ? 0x40 : 0x00;
    m->gc[6] = 0x05;
    m->gc[7] = 0x0F;
    m->gc[8] = 0xFF;
    memset(m->crtc, 0, sizeof m->crtc);
    m->crtc[0x13] = 0x28;
    m->crtc[0x09] = (m->vmode == 0x13 || m->vmode == 0x0D) ? 0x41 : 0x4F;
    m->crtc[0x14] = 0x40; m->crtc[0x17] = 0xA3;
    for (int i = 0; i < 16; i++) m->attr[i] = (uint8_t)(i < 8 ? i : i + 0x30);
    if (m->vmode == 0x0D || m->vmode == 0x0E) for (int i = 0; i < 16; i++) m->attr[i] = (uint8_t)(i < 8 ? i : i + 8);
    m->attr[0x10] = (m->vmode == 0x13) ? 0x41 : 0x01;
    m->dac_mask = 0xFF;
    /* default palette */
    for (int i = 0; i < 16; i++) vga_set_dac(m, i, vga_default_16[i][0], vga_default_16[i][1], vga_default_16[i][2]);
    if (m->vmode == 0x0D || m->vmode == 0x0E || m->vmode == 0x10 || m->vmode == 0x12 || m->vmode < 4)
        for (int i = 0; i < 16; i++) { int j = i < 8 ? i : i + 8; (void)j; }
    for (int i = 16; i < 32; i++) { uint8_t g = (uint8_t)((i - 16) * 63 / 15); vga_set_dac(m, i, g, g, g); }
    for (int i = 32; i < 256; i++) {
        int k = (i - 32) % 24, grp = (i - 32) / 24;
        double hue = k / 24.0 * 6.0;
        double rr = fabs(fmod(hue + 0.0, 6.0) - 3.0) - 1.0, gg = 2.0 - fabs(fmod(hue + 4.0, 6.0) - 2.0), bb = 2.0 - fabs(fmod(hue + 2.0, 6.0) - 2.0);
        (void)gg; (void)bb;
        double r = fmin(fmax(rr, 0), 1), g = fmin(fmax(2.0 - fabs(fmod(hue, 6.0) - 2.0), 0), 1), b = fmin(fmax(2.0 - fabs(fmod(hue, 6.0) - 4.0), 0), 1);
        double inten = grp < 3 ? 1.0 : (grp < 6 ? 0.45 : 0.25), sat = (grp % 3 == 0) ? 1.0 : (grp % 3 == 1 ? 0.5 : 0.25);
        if (i >= 248) { vga_set_dac(m, i, 0, 0, 0); continue; }
        vga_set_dac(m, i, (uint8_t)(63 * inten * (1 - sat + sat * r)), (uint8_t)(63 * inten * (1 - sat + sat * g)), (uint8_t)(63 * inten * (1 - sat + sat * b)));
    }
    if (m->vmode == 0x10 || m->vmode == 0x12 || m->vmode < 4) {
        /* 16-colour modes map attribute values straight into DAC 0-63 (EGA style) */
        for (int i = 0; i < 64; i++) {
            int r = ((i >> 2) & 1) * 42 + ((i >> 5) & 1) * 21, g = ((i >> 1) & 1) * 42 + ((i >> 4) & 1) * 21, b = (i & 1) * 42 + ((i >> 3) & 1) * 21;
            vga_set_dac(m, i, (uint8_t)r, (uint8_t)g, (uint8_t)b);
        }
        for (int i = 0; i < 16; i++) m->attr[i] = (uint8_t)(i < 8 ? (i == 6 ? 0x14 : i) : i + 0x30);
    }
    if (m->vmode == 0x0D || m->vmode == 0x0E) {
        /* 200-line EGA modes: as the VGA BIOS, DAC 0-63 hold the 16 CGA colours,
         * bit 4 of the attribute value being the intensity (attr 0-7, 10h-17h) */
        for (int i = 0; i < 64; i++) {
            const uint8_t *c = vga_default_16[(i & 7) | ((i & 0x10) ? 8 : 0)];
            vga_set_dac(m, i, c[0], c[1], c[2]);
        }
    }
    if (clear) {
        if (m->vmode == 0x13 || m->vmode >= 0x0D) { memset(m->mem + 0xA0000, 0, 0x10000); memset(m->vram, 0, 4 * 65536); }
        else if (m->vmode >= 4 && m->vmode <= 6) memset(m->mem + 0xB8000, 0, 0x4000); /* CGA graphics: black */
        else for (int i = 0; i < 80 * 25; i++) { m->mem[0xB8000 + i * 2] = ' '; m->mem[0xB8000 + i * 2 + 1] = 7; }
    }
    m->planar = -1;
    vga_update_mapping(m);
    m->mem[0x449] = (uint8_t)m->vmode;
    machine_logf(m, 1, "set video mode %02X\n", mode);
}

Machine *machine_create(const char *gamedir, const char *exe, const char *args) {
    Machine *m = calloc(1, sizeof *m);
    m->mem = calloc(1, MEM_SIZE);
    m->vram = calloc(4, 65536);
    snprintf(m->gamedir, sizeof m->gamedir, "%s", gamedir);
    m->log = stderr;
    m->log_level = 0;
    m->ips = 20.0;
    m->mouse_click_once = 1;
    m->sky_flash_ci = -1;
    m->area_cur = -1;
    m->ltn_pause_lo = 6000; m->ltn_pause_hi = 20000; m->ltn_murk = 1; m->murk_dist = -1;
    m->clock_base = (double)time(NULL);
    m->mouse_keep_on_reset = 1;
    m->audio_rate = 0;
    m->cpu.mem = m->mem;
    m->cpu.host = m;
    m->cpu.in8 = port_in;
    m->cpu.out8 = port_out;
    m->cpu.vga_rd = vga_rd;
    m->cpu.vga_wr = vga_wr;
    cpu_reset(&m->cpu);
    m->pic_imr = 0xB8; /* timer, keyboard, cascade, mouse unmasked */
    m->pit_rw[0] = 3; m->pit_mode[0] = 3;
    m->next_irq0_us = pit_period_us(m, 0);
    m->joy_axis[2] = m->joy_axis[3] = -2.0f; /* second stick absent */
    m->joy_autocal = 1;
    m->typ_rate_hz = 30.0;
    m->typ_delay_us = 250000.0;
    m->mouse_present = 1;
    m->mouse_maxx = 639; m->mouse_maxy = 199;
    m->mouse_x = 320; m->mouse_y = 100;
    OPL3_Reset(&m->opl, 44100);
    adl_patch(m);
    hle_init(m);
    vga_set_mode(m, 3, 1);
    m->adapter_given = args && *args;
    if (hle_load_program(m, exe, args) != 0) {
        machine_destroy(m);
        return NULL;
    }
    return m;
}

void machine_set_audio_rate(Machine *m, int rate) {
    m->audio_rate = rate;
    OPL3_Reset(&m->opl, (uint32_t)rate);
    adl_patch(m);
    m->audio_gen_pos = m->time_us * rate / 1e6;
    for (int id = 0; id < SFX_COUNT; id++) m->sfx_active[id] = 0;
    m->sfx_next = 1e300;
}

void machine_destroy(Machine *m) {
    if (m) { for (int i = 0; i < SCREEN_PICS; i++) free(m->screen_img[i]); free(m->jr_scroll); free(m->jr_font); free(m->jr_trade); free(m->jr_map); free(m->jr_marks); }
    if (!m) return;
    for (int i = 0; i < MAX_FILES; i++) if (m->files[i]) fclose(m->files[i]);
    free(m->vram);
    free(m->mem);
    free(m);
}

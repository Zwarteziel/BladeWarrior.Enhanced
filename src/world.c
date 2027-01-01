/* Blade Warrior Enhanced - the world: the start-up at the speed of an old
 * PC, the patched main and Options menus (with music), lightning and the
 * colours of the Amiga version (sky per area, Murk's hell, the laboratory,
 * the ingredients), and the screens recognised in video memory.
 * GPL-3.0-or-later. */
#include "bw.h"
#include "game.h"
#include "hle.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The main menu and the Options menu (01D1:5C6F and 5B18). A hook where the
 * main menu is shown tells the music to play. The Options menu gets a sixth
 * entry, "Music", above "Sound", and loses Speed and Scroll: its item table
 * (Mouse, Music, Sound, Exit) is written to DS:2A54 (the
 * text "Insufficient memory for smooth scrolling", which never shows with
 * enough memory) with the Music line at DS:2A70, and a hook after the menu
 * call turns the choice back into the game's own numbers. */
void bw_music_line(Machine *m) {
    if (!B.opt_ds) return;   /* the menus are not there yet */
    uint8_t *d = m->mem + ((uint32_t)B.opt_ds << 4);
    snprintf((char *)d + 0x2A70, 16, "%-7s%8s", "Music", B.music_on ? "Enabled" : "Disabled");
}
void bw_menu_hook(Machine *m, int k) {
    CPU *c = &m->cpu;
    if (k == HOOK_SPELL_HIT) { B.spell_icount = c->icount; return; }   /* a flying spell hit something */
    if (k == HOOK_MAIN_MENU) { B.main_menu = 1; B.menu_left_us = 0; return; }   /* the main menu is shown */
    /* after the Options menu returned its choice in AX */
    uint16_t ax = c->r[AX];
    if (ax == 1) {                                      /* Music: toggle, show the menu again */
        B.music_on = !B.music_on; B.music_changed = 1;
        bw_music_line(m);
        bw_music_update(m);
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
    if (!amm || !aop || !B.game_ds) return;
    uint8_t *d = m->mem + ((uint32_t)B.game_ds << 4);
    if (memcmp(d + 0x2A53, "Insufficient", 12) || memcmp(d + 0x29EE, "Sound", 5)) return;
    B.opt_ds = B.game_ds;
    /* the new item table: Mouse, Music, Sound, Exit, end. Speed and Scroll
     * are left out: the frame rate is BWE's, and the scrolling stays smooth */
    uint16_t items[5] = {0x29CE, 0x2A70, 0x29EE, 0x2A0E, 0};
    for (int i = 0; i < 5; i++) {
        d[0x2A54 + i * 4] = (uint8_t)items[i]; d[0x2A55 + i * 4] = (uint8_t)(items[i] >> 8);
        d[0x2A56 + i * 4] = i < 4 ? (uint8_t)B.game_ds : 0; d[0x2A57 + i * 4] = i < 4 ? (uint8_t)(B.game_ds >> 8) : 0;
    }
    d[0x6410] = 0;   /* speed: Fast (one retrace per frame) */
    d[0x640D] = 0;   /* scrolling: Smooth */
    bw_music_line(m);
    m->mem[aop + 2] = 0x54; m->mem[aop + 3] = 0x2A;     /* mov ax,2A54 */
    m->cpu.hook_lin[HOOK_MAIN_MENU] = amm + 10;         /* the call of the main menu */
    m->cpu.hook_lin[HOOK_OPTIONS] = aop + 18;           /* after the Options menu call (add sp,0Ch) */
    B.menus_patched = 1;
    machine_logf(m, 1, "menus patched (main %05X, options %05X)\n", amm, aop);
}
/* Start-up (adapter menu, logo, title screen) at the speed of an old PC:
 * from the start of the program until the main menu first asks for the
 * mouse (machine.phase_ips; set up by bw_start) */
void bw_end_intro(Machine *m) {
    if (B.intro_phase != 1) return;
    B.intro_phase = 2;
    m->phase_ips = 0;
}

void bw_intro_event(Machine *m, int ev) {
    if (ev == 0) {
        B.mode_sets++;
        /* With the adapter on its command line (BLADE VGA) the game skips
         * its adapter menu, but also the Image Works logo and the title
         * screen (main: `if (argc == 1)` at 01D1:0C44). Make that test see
         * one argument more, so the start-up stays as it was. */
        if (B.mode_sets == 1 && !m->cpu.hook_lin[HOOK_SPELL_HIT]) {
            /* where a flying spell hits: the call of the damage routine at 01D1:4862 */
            static const uint8_t pat[] = {0x26, 0x8B, 0x47, 0x2F, 0x05, 0x04, 0x00, 0x50, 0x26, 0xFF, 0x77, 0x2D, 0x26, 0xFF, 0x77, 0x2B, 0xE8};
            for (uint32_t a = 0x500; a + sizeof pat < 0xA0000; a++)
                if (m->mem[a] == 0x26 && !memcmp(m->mem + a, pat, sizeof pat)) { m->cpu.hook_lin[HOOK_SPELL_HIT] = a + 16; machine_logf(m, 1, "spell hits at %05X\n", a + 16); break; }
        }
        if (B.adapter_given && B.mode_sets == 1) {
            static const uint8_t pat[] = {0x83, 0x7E, 0x04, 0x01, 0x75, 0x23, 0xB8, 0xC8, 0x00, 0x50};
            for (uint32_t a = 0x500; a + sizeof pat < 0xA0000; a++)
                if (m->mem[a] == 0x83 && !memcmp(m->mem + a, pat, sizeof pat)) { m->mem[a + 3] = 0x02; machine_logf(m, 1, "start-up kept (argc test at %05X)\n", a); break; }
        }
        return;
    }
    /* the main menu (after the adapter menu) asks for the mouse: from now on
     * the title screen is over, whatever the start-up speed */
    int sets = B.adapter_given ? 1 : 2;   /* without the adapter menu, one mode set less */
    if (!B.menus_patched && B.game_ds) menu_patch(m);   /* the game's data segment is known now */
    int first = !B.menu_reached && B.mode_sets >= sets;
    if (B.mode_sets >= sets) B.menu_reached = 1;
    if (first) {
        /* the first main menu (after the adapter menu) asks for the mouse:
         * the music goes on, also when the start-up was skipped (Esc/Start) */
        if (B.intro_phase == 1) { bw_end_intro(m); machine_logf(m, 1, "intro ends (main menu)\n"); }
        B.main_menu = 1;
        bw_music_update(m);
    }
}
/* ---- lightning, as in the Amiga version ----
 * Flashes come in bursts of 2 to 4, each 40 - 70 ms with 50 - 120 ms between
 * them (measured from a recording of the Amiga version); between bursts a
 * random pause. Only while the sky is visible (outside, not in menus).
 * Returns 1 while a flash is on. */
static double ltn_rand(Machine *m) {
    B.ltn_seed = B.ltn_seed * 1103515245u + 12345u;
    return ((B.ltn_seed >> 8) & 0xFFFF) / 65536.0;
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
    if (!B.game_ds) return -1;
    const uint8_t *d = m->mem + ((uint32_t)B.game_ds << 4);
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
    if (!B.lightning || !B.menu_reached) return 0;   /* not on the title screen */
    double t = m->time_us / 1000.0; /* ms */
    if (!B.ltn_seed) B.ltn_seed = (uint32_t)(m->clock_base) | 1;
    if (t - B.murk_check_t > 500 || t < B.murk_check_t) { B.murk_dist = murk_distance(m); B.murk_check_t = t; }
    /* pause between bursts: as set, and shorter while Murk comes near */
    double lo = B.ltn_pause_lo, hi = B.ltn_pause_hi;
    if (B.ltn_murk && B.murk_dist >= 0) {
        if (B.murk_dist <= 1)      { lo = 700;  hi = 2000; }
        else if (B.murk_dist <= 3) { lo = 1500; hi = 4500; }
        else if (B.murk_dist <= 6) { lo = lo / 2; hi = hi / 2; }
        if (hi < lo) hi = lo;
    }
    if (B.ltn_next == 0) B.ltn_next = t + lo + ltn_rand(m) * (hi - lo);
    if (B.ltn_next > t + hi) B.ltn_next = t + lo + ltn_rand(m) * (hi - lo); /* Murk came near */
    if (!B.sky_visible) {
        /* no sky: nothing to light; do not save up flashes */
        if (t > B.ltn_next && !B.ltn_left) B.ltn_next = t + 1000 + ltn_rand(m) * 2000;
        return 0;
    }
    if (!B.ltn_left && t >= B.ltn_next) {   /* new burst */
        B.ltn_left = 2 + (int)(ltn_rand(m) * 3); B.ltn_bursts++;
        /* thunder: the nearer Murk, the sooner, louder and sharper */
        /* each distance has its own thunders, one chosen at random */
        static const int far[4] = {SFX_THUNDER_FAR, SFX_THUNDER_FAR2, SFX_THUNDER_AMIGA_FAR, SFX_THUNDER_AMIGA_FAR2};
        /* near and overhead: only the Amiga-style thunders (the older ones,
         * SFX_THUNDER_NEAR / CLOSE and their 2, sounded like an instrument
         * next to them and are no longer used) */
        int d = B.murk_dist, r = (int)(ltn_rand(m) * 12);
        if (d >= 0 && d <= 2)      { B.thunder_kind = r & 1 ? SFX_THUNDER_AMIGA_CLOSE2 : SFX_THUNDER_AMIGA_CLOSE; B.thunder_quiet = 0; B.thunder_at = t + ltn_rand(m) * 80; }
        else if (d >= 0 && d <= 5) { B.thunder_kind = r & 1 ? SFX_THUNDER_AMIGA_NEAR2 : SFX_THUNDER_AMIGA_NEAR;  B.thunder_quiet = 0; B.thunder_at = t + 150 + ltn_rand(m) * 250; }
        else if (d >= 0 && d <= 8) { B.thunder_kind = far[r % 4];   B.thunder_quiet = 2; B.thunder_at = t + 600 + ltn_rand(m) * 600; }
        else                       { B.thunder_kind = far[r % 2];   B.thunder_quiet = 6; B.thunder_at = t + 1200 + ltn_rand(m) * 1000; } /* only A and A2 */
    }
    if (B.ltn_left && t >= B.ltn_next) {
        if (t < B.ltn_on_until) return 1;
        if (B.ltn_on_until > B.ltn_next) {   /* a flash has just ended */
            B.ltn_left--;
            if (B.ltn_left) B.ltn_next = t + 50 + ltn_rand(m) * 70;
            else B.ltn_next = t + lo + ltn_rand(m) * (hi - lo);
            return 0;
        }
        B.ltn_on_until = t + 40 + ltn_rand(m) * 30;  /* start a flash */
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
    uint32_t a = B.spikes_addr;
    if (!a || memcmp(mem + a, hdr, 4)) {
        if (B.spikes_scan-- > 0) return;
        B.spikes_scan = 35;
        a = 0;
        for (uint32_t i = 0x500; i + 4 + 7 * FR <= 0xA0000; i++) {
            if (mem[i] != 0x40 || memcmp(mem + i, hdr, 4)) continue;
            /* frame 3 (the spikes just coming up) is empty above row 41 */
            const uint8_t *f3 = mem + i + 4 + 3 * FR; int empty = 1;
            for (int k = 0; k < 41 * BPR && empty; k++) if (f3[k]) empty = 0;
            if (empty && (f3[41 * BPR] | f3[41 * BPR + 1] | f3[41 * BPR + 2] | f3[41 * BPR + 3] | f3[41 * BPR + 4] | f3[41 * BPR + 5] | f3[41 * BPR + 6] | f3[41 * BPR + 7])) { a = i; break; }
        }
        B.spikes_addr = a;
        if (!a) return;
    }
    uint8_t *f6 = mem + a + 4 + 6 * FR;
    if (!memcmp(f6, B.spikes_done, FR)) return;   /* already moved */
    memcpy(B.spikes_orig, f6, FR);
    memmove(f6 + 3 * BPR, f6, (H - 3) * BPR);
    memset(f6, 0, 3 * BPR);
    memcpy(B.spikes_done, f6, FR);
}

static void amiga_sprites(Machine *m) {
    if (!B.amiga_sprites || !B.menu_reached || !m->stat_dac) return;
    spikes_fix(m);
    uint8_t *mem = m->mem;
    uint32_t a = B.sheet_addr;
    if (!a || memcmp(mem + a, sheet_hdr, 4)) {
        if (B.sheet_scan-- > 0) return;
        B.sheet_scan = 35;
        a = 0;
        for (uint32_t i = 0x500; i + 4 + 76 * 160 <= 0xA0000; i++)
            if (mem[i] == 0x10 && !memcmp(mem + i, sheet_hdr, 4)) {
                /* sprite 41 (lightning bolt) is colour 14 everywhere: a check */
                const uint8_t *s = mem + i + 4 + 41 * 160;
                if (!memcmp(s, s + 96, 32) && !memcmp(s, s + 128, 32)) { a = i; break; }
            }
        B.sheet_addr = a;
        if (!a) return;
    }
    /* recolour from the original once each time the game has (re)loaded
     * the sheet: what is there differs from what was written last time */
    uint8_t *spr = mem + a + 4 + 17 * 160;
    if (!memcmp(spr, B.mandrake_done, sizeof B.mandrake_done)) return;
    memcpy(B.mandrake_orig, spr, sizeof B.mandrake_orig);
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
    memcpy(B.mandrake_done, spr, sizeof B.mandrake_done);
}

/* on or off; off puts the game's own pictures back where they were changed */
void bw_set_amiga_sprites(Machine *m, int on) {
    B.amiga_sprites = on;
    if (on) return;
    if (B.spikes_addr) {
        uint8_t *f6 = m->mem + B.spikes_addr + 4 + 6 * sizeof B.spikes_done;
        if (!memcmp(f6, B.spikes_done, sizeof B.spikes_done)) memcpy(f6, B.spikes_orig, sizeof B.spikes_orig);
    }
    if (B.sheet_addr) {
        uint8_t *spr = m->mem + B.sheet_addr + 4 + 17 * 160;
        if (!memcmp(spr, B.mandrake_done, sizeof B.mandrake_done)) memcpy(spr, B.mandrake_orig, sizeof B.mandrake_orig);
    }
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
    if (!B.area_colours || !B.menu_reached || !m->stat_dac || !B.hades_visible) return;
    for (int i = 0; i < 16; i++) { int s = hades_slot(pal[i]); if (s >= 0) pal[i] = amiga[s]; }
}

/* The laboratory. Entered from the trade screen (to offer something of
 * value), the game draws it without setting its colours, so in VGA it keeps
 * the colours of the trade screen. BWE recognises the laboratory picture in
 * video memory and gives it the colours the game sets when you enter it from
 * your tower. */
static const uint32_t lab_pal[16] = {   /* as the game sets them (RGB) */
    0x000000, 0x828200, 0x414120, 0xC3C3A2, 0xA2A282, 0x828261, 0x616141, 0x202000,
    0x414161, 0x202041, 0x000020, 0xA20000, 0x610000, 0xC38200, 0x2082E3, 0x61C3E3,
};
/* block `index` of a .POL file, unpacked (NULL if missing or too small) */
uint8_t *bw_pol_block(Machine *m, const char *dospath, int index, size_t want) {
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
    if (!B.screen_tried) {
        B.screen_tried = 1;
        for (int i = 0; i < SCREEN_PICS; i++) {
            B.screen_img[i] = bw_pol_block(m, screen_pics[i].file, screen_pics[i].block, 4 + 24000);
            B.screen_planes[i] = 4;
            if (B.screen_img[i] && screen_pics[i].id == SCREEN_SCROLL) B.screen_planes[i] = 3;
        }
    }
    for (int i = 0; i < SCREEN_PICS; i++) {
        const uint8_t *img = B.screen_img[i];
        if (!img) continue;
        img += 4;
        int same = 0, total = 0;
        for (int p = 0; p < 4; p++)
            for (int o = 0; o < 8000; o += 7, total++)
                same += m->vram[p * 65536 + ((start + o) & 0xFFFF)] == (p < B.screen_planes[i] ? img[p * 8000 + o] : 0);
        if (same * 10 >= total * 7) { B.screen_pic = i; return screen_pics[i].id; }
    }
    return SCREEN_OTHER;
}

uint32_t bw_area_rgb(Machine *m, int path, int slot) {
    int a = B.area_colours && m->stat_dac && path >= 0 && path < 16 ? B.area_of_path[path] : AREA_DOS;
    if (a < 0 || a >= AREA_PALETTES) a = AREA_DOS;
    const uint8_t *c = area_palettes[a][slot & 3];
    return ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
}
int bw_menu_screen(void) {
    int s = B.screen;
    return s == SCREEN_SCROLL || s == SCREEN_MAP || s == SCREEN_INVENTORY || s == SCREEN_LAB || s == SCREEN_TRADE;
}

static void lab_colours(Machine *m, uint32_t *pal) {
    if (!m->stat_dac || !B.menu_reached || B.screen != SCREEN_LAB) return;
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
    if (!B.area_colours || !B.menu_reached || !m->stat_dac || !B.sky_visible || !B.game_ds) { B.area_cur = -1; return; }
    const uint8_t *d = m->mem + ((uint32_t)B.game_ds << 4);
    int path = d[0xF5] | (d[0xF6] << 8);
    /* path 17 is Murk's hell: the sky is still shown for a moment on the
     * way there, in the colours of the path he caught you on */
    int want = path >= 0 && path < 16 ? B.area_of_path[path] : (B.area_cur >= 0 ? B.area_cur : B.area_of_path[0]);
    if (want < 0 || want >= AREA_PALETTES) want = 0;
    double t = m->time_us / 1000.0;
    if (B.area_cur < 0) { B.area_cur = B.area_from = want; B.area_t0 = t - 1e6; }
    else if (want != B.area_cur) {
        /* start a blend from the colours shown now */
        double k = (t - B.area_t0) / 500.0; if (k > 1) k = 1;
        for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++)
            B.area_mix[i][c] = (float)(area_palettes[B.area_from][i][c] * (1 - k) + area_palettes[B.area_cur][i][c] * k);
        B.area_from = -1; B.area_cur = want; B.area_t0 = t;
    }
    double k = (t - B.area_t0) / 500.0; if (k > 1) k = 1;
    float col[4][3];
    for (int i = 0; i < 4; i++) for (int c = 0; c < 3; c++) {
        float from = B.area_from >= 0 ? area_palettes[B.area_from][i][c] : B.area_mix[i][c];
        col[i][c] = (float)(from * (1 - k) + area_palettes[B.area_cur][i][c] * k);
    }
    if (k >= 1) B.area_from = B.area_cur;
    /* replace the four sky colours wherever they are in the palette */
    for (int i = 0; i < 16; i++) {
        int r = pal[i] & 255, g = (pal[i] >> 8) & 255, b = (pal[i] >> 16) & 255, slot = sky_slot(r, g, b);
        /* The DOS game's own storm when Murk is near: every half second it
         * makes colour 1 (light cyan: clouds and the moon) white or dark
         * blue, so the moon turns into a white or blue disc. Without
         * murk_storm colour 1 stays light cyan; the lightning remains. */
        if (i == 1 && !B.murk_storm && (slot == 3 || slot == 0)) slot = 2;
        if (slot < 0) continue;
        pal[i] = 0xFF000000u | ((uint32_t)(col[slot][2] + 0.5f) << 16) | ((uint32_t)(col[slot][1] + 0.5f) << 8) | (uint32_t)(col[slot][0] + 0.5f);
    }
}

/* where the knight and Murk are (for the frontend's position display);
 * returns 0 when unknown */
int bw_position(Machine *m, int *path, int *place, int *murk_path, int *murk_place, int *murk_dist) {
    if (!B.game_ds || !B.menu_reached) return 0;
    const uint8_t *d = m->mem + ((uint32_t)B.game_ds << 4);
    *path = d[0xF5] | (d[0xF6] << 8);
    *place = (d[0xF7] | (d[0xF8] << 8)) / 160;
    *murk_path = d[0x1DF] | (d[0x1E0] << 8);
    *murk_place = d[0x1E1] | (d[0x1E2] << 8);
    *murk_dist = murk_distance(m);
    return *path >= 0 && *path < 16;
}

/* GameInfo.palette: every frame of the 16-colour modes, with the colour
 * number of every pixel (ci) and the colours the game set (pal), which are
 * changed here before the core applies them */
void bw_palette(Machine *m, uint32_t pal[16], const uint32_t *ci, int W, int H) {
    {
        uint32_t start = ((uint32_t)m->crtc[0x0C] << 8) | m->crtc[0x0D];
        /* how often each colour is in the upper part */
        int cnt[16] = {0};
        for (int i = 0; i < W * (H < 120 ? H : 120); i++) cnt[ci[i] & 15]++;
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
        if (outside) B.sky_hold = 6;
        else if (B.sky_hold > 0) B.sky_hold = other_sky > 1500 ? 0 : B.sky_hold - 1;
        B.sky_visible = outside || B.sky_hold > 0;
        if (outside) B.sky_flash_ci = slot_ci[1];   /* lightning lights the cyan */
        /* Murk's hell: lots of dark red, flames of dark grey, brown and
         * yellow, and nothing else in colour (menus have white scrolls) */
        int hs[4] = {0}, other = 0;
        for (int i = 0; i < 16; i++) {
            uint32_t c = m->palette_rgba[m->attr[i] & 0x3F];
            int s = hades_slot(c);
            if (s >= 0) hs[s] += cnt[i];
            else if (c & 0xFFFFFF) other += cnt[i];
        }
        B.hades_visible = W == 320 && m->vmode == 0x0D && !outside && hs[0] >= 3000 && hs[1] + hs[2] >= 300 && other < 50;
        B.screen = W == 320 && m->vmode == 0x0D && !outside ? screen_recognise(m, start) : SCREEN_OTHER;
        /* back in the world (or another screen) for a second: the menu is
         * over. Not at once: after Esc the world can still show for a few
         * frames before the game draws its menu. Only while the main menu is
         * on: when the intro ends the title screen can still show for a few
         * frames, and the time before must not count */
        if (B.screen == SCREEN_SCROLL || !B.main_menu) B.menu_left_us = 0;   /* counts only while the main menu is on */
        else if (!B.menu_left_us) B.menu_left_us = m->time_us;
        else if (m->time_us - B.menu_left_us > 1e6) B.main_menu = 0;
        bw_music_update(m);
        /* the journal's map: the places the knight has been */
        if (outside && B.game_ds && B.menu_reached && B.map_log) {
            const uint8_t *d = m->mem + ((uint32_t)B.game_ds << 4);
            int p = d[0xF5] | (d[0xF6] << 8), x = (int16_t)(d[0x10B] | (d[0x10C] << 8));
            if (p >= 0 && p < 16 && x >= 0 && x < 16 * 320) B.visited[p] |= (uint16_t)(1u << (x / 320));
        }
        if (m->vmode == 0x0D) { area_colours(m, pal); hades_colours(m, pal); lab_colours(m, pal); amiga_sprites(m); }
        int flash = m->vmode == 0x0D && lightning_update(m);
        /* the Amiga's lightning: the second darkest of the four sky colours
         * turns white */
        if (flash && B.sky_flash_ci >= 0) pal[B.sky_flash_ci] = 0xFFF1F1F1u;
    }
}

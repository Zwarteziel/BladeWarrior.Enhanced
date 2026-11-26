/* Blade Warrior Enhanced - the journal (J): the scrolls found in the world and
 * the hints heard from the wizards, shown on the game's own scroll picture
 * (EGA\SCROLL.POL) in the game's own font (FONT.B). GPL-3.0-or-later.
 *
 * What the game keeps (see the reverse-engineering notes):
 * - scrolls: 16, object codes 0xE1-0xF0; picking one up removes its entry
 *   from the placement list DS:01E3 (200 x 5 bytes; word +3 = index into the
 *   object table DS:181A, 13-byte records, byte 0 = object code). Their texts
 *   are far pointers at DS:2F9F (4 bytes each).
 * - wizard hints: TRADE.XTX, for wizard n the strings from offset DS:2E23[n];
 *   strings 4 and 5 are its two hints; bit 0 / bit 1 of byte +0x14 of the
 *   wizard record DS:0136 + n * 0x17 is set once it has told them. */
#include "machine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int host_resolve(Machine *m, const char *dospath, char *out, size_t outsz, int *exists);
uint8_t *machine_pol_block(Machine *m, const char *dospath, int index, size_t want);

#define DSB(o) (m->mem + (((uint32_t)m->game_ds << 4) + (uint16_t)(o)))
static unsigned ds16(Machine *m, unsigned o) { const uint8_t *p = DSB(o); return p[0] | (p[1] << 8); }

static void load_assets(Machine *m) {
    if (m->jr_loaded) return;
    m->jr_loaded = 1;
    m->jr_scroll = machine_pol_block(m, "\\EGA\\SCROLL.POL", 0, 4 + 24000);
    m->jr_font = machine_pol_block(m, "\\FONT.B", 0, 768);
    m->jr_trade = machine_pol_block(m, "\\TRADE.XTX", 0, 1000);
    if (m->map_log) {   /* journal_map=on */
        m->jr_map = machine_pol_block(m, "\\EGA\\MAP.POL", 0, 4 + 32000);
        m->jr_marks = machine_pol_block(m, "\\EGA\\MAP.POL", 1, 4 + 4 * 160);
    }
    if (m->jr_trade) {   /* its size: first word of the file */
        char host[1200]; int exists = 0;
        m->jr_trade_len = 0;
        if (!host_resolve(m, "\\TRADE.XTX", host, sizeof host, &exists) && exists) {
            FILE *f = fopen(host, "rb");
            if (f) { int lo = fgetc(f), hi = fgetc(f); fclose(f); if (lo >= 0 && hi >= 0) m->jr_trade_len = lo | (hi << 8); }
        }
    }
}

static void collect(Machine *m) {
    m->jr_count[0] = m->jr_count[1] = 0;
    if (!m->game_ds) return;
    /* scrolls still lying in the world */
    int present[16] = {0};
    for (int k = 0; k < 200; k++) {
        int idx = (int16_t)ds16(m, 0x1E3 + k * 5 + 3);
        if (idx < 0 || idx > 400) continue;
        int code = *DSB(0x181A + idx * 13);
        if (code >= 0xE1 && code <= 0xF0) present[code - 0xE1] = 1;
    }
    for (int i = 0; i < 16; i++) {
        if (present[i]) continue;
        unsigned off = ds16(m, 0x2F9F + i * 4), seg = ds16(m, 0x2F9F + i * 4 + 2);
        const char *s = (const char *)m->mem + (((uint32_t)seg << 4) + off);
        if (((uint32_t)seg << 4) + off >= 0x100000) continue;
        m->jr_text[0][m->jr_count[0]++] = s;
    }
    /* hints the wizards have told */
    if (m->jr_trade) {
        for (int n = 0; n < 7; n++) {
            int told = *DSB(0x136 + n * 0x17 + 0x14) & 3;
            unsigned o = ds16(m, 0x2E23 + n * 2);
            if (!told || o >= (unsigned)m->jr_trade_len) continue;
            const char *p = (const char *)m->jr_trade + o, *end = (const char *)m->jr_trade + m->jr_trade_len;
            for (int k = 0; k < 6 && p < end; k++) {
                if (k >= 4 && (told & (1 << (k - 4)))) m->jr_text[1][m->jr_count[1]++] = p;
                p += strnlen(p, (size_t)(end - p)) + 1;
            }
        }
    }
}

int machine_journal_open(Machine *m) {
    if (m->journal || !m->menu_reached || !m->game_ds || !m->sky_visible || m->vmode != 0x0D) return 0;
    load_assets(m);
    if (!m->jr_scroll || !m->jr_font) return 0;
    collect(m);
    m->journal = 1;
    if (m->jr_tab < 2 && m->jr_page[m->jr_tab] >= m->jr_count[m->jr_tab]) m->jr_page[m->jr_tab] = 0;
    return 1;
}
void machine_journal_close(Machine *m) { m->journal = 0; }
int machine_journal_active(Machine *m) { return m->journal; }
void machine_journal_key(Machine *m, int key) {
    int t = m->jr_tab, n = t < 2 ? m->jr_count[t] : 0;
    switch (key) {
    case JOURNAL_LEFT: if (n) m->jr_page[t] = (m->jr_page[t] + n - 1) % n; break;
    case JOURNAL_RIGHT: if (n) m->jr_page[t] = (m->jr_page[t] + 1) % n; break;
    case JOURNAL_SCROLLS: m->jr_tab = 0; break;
    case JOURNAL_HINTS: m->jr_tab = 1; break;
    case JOURNAL_MAPPED: if (m->jr_map) m->jr_tab = 2; break;
    case JOURNAL_TAB: m->jr_tab = (m->jr_tab + 1) % (m->jr_map ? 3 : 2); break;
    case JOURNAL_TAB_BACK: m->jr_tab = (m->jr_tab + (m->jr_map ? 2 : 1)) % (m->jr_map ? 3 : 2); break;
    }
    if (m->jr_tab < 2 && m->jr_page[m->jr_tab] >= m->jr_count[m->jr_tab]) m->jr_page[m->jr_tab] = 0;
}

/* ---------------------------------------------------------------- drawing */
static const uint32_t jr_col[8] = {   /* SCROLL.POL colours as the game shows them in VGA (ABGR) */
    0xFF000000u, 0xFFFFFFFFu, 0xFFAAAAAAu, 0xFF0055AAu, 0xFF555555u, 0xFF55FF55u, 0xFF00AA00u, 0xFFFFFFFFu };
#define INK 0xFF000000u
#define WHITE 0xFFFFFFFFu
#define DIM 0xFF707070u

static void text(Machine *m, uint32_t *px, int x, int y, const char *s, int len, uint32_t col) {
    for (int i = 0; i < len; i++, x += 8) {
        int ch = (unsigned char)s[i];
        if (ch < 32 || ch > 127) ch = ' ';
        const uint8_t *g = m->jr_font + (ch - 32) * 8;
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++)
                if (g[r] & (0x80 >> b) && x + b >= 0 && x + b < 320 && y + r >= 0 && y + r < 200)
                    px[(y + r) * 320 + x + b] = col;
    }
}
static void centred(Machine *m, uint32_t *px, int cx, int y, const char *s, int len, uint32_t col) {
    text(m, px, cx - len * 4, y, s, len, col);
}

/* word wrap: lines of at most `width` characters */
static int wrap(const char *s, int width, int starts[], int lens[], int max) {
    int n = 0, len = (int)strlen(s);
    int i = 0;
    while (i < len && n < max) {
        while (i < len && (s[i] == ' ' || s[i] == '\n' || s[i] == '\t')) i++;
        if (i >= len) break;
        int end = i, last_space = -1;
        while (end < len && end - i < width && s[end] != '\n') { if (s[end] == ' ') last_space = end; end++; }
        if (end < len && end - i >= width && s[end] != ' ' && last_space > i) end = last_space;
        int e = end; while (e > i && (s[e - 1] == ' ' || s[e - 1] == '\t')) e--;
        starts[n] = i; lens[n] = e - i; n++;
        i = end;
    }
    return n;
}

static void tabs(Machine *m, uint32_t *px, int y) {
    static const char *names[3] = {"Scrolls", "Hints", "Mapped"};
    int n = m->jr_map ? 3 : 2, width = (n - 1) * 24;   /* centred above the parchment */
    for (int i = 0; i < n; i++) width += (int)strlen(names[i]) * 8;
    int x0 = 153 - width / 2;
    for (int i = 0; i < n; i++) {
        int len = (int)strlen(names[i]);
        text(m, px, x0, y, names[i], len, m->jr_tab == i ? WHITE : DIM);
        if (m->jr_tab == i) for (int x = 0; x < len * 8; x++) px[(y + 10) * 320 + x0 + x] = WHITE;
        x0 += len * 8 + 24;
    }
}

static uint32_t abgr(uint32_t rgb) { return 0xFF000000u | ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF); }
static void dot(uint32_t *px, int x, int y, int r, uint32_t col) {
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (x + dx >= 0 && x + dx < 320 && y + dy >= 0 && y + dy < 190) px[(y + dy) * 320 + x + dx] = col;
}
static void line(uint32_t *px, int x0, int y0, int x1, int y1, int r, uint32_t col) {
    int dx = abs(x1 - x0), dy = abs(y1 - y0), n = dx > dy ? dx : dy;
    for (int i = 0; i <= n; i++) dot(px, x0 + (n ? (x1 - x0) * i / n : 0), y0 + (n ? (y1 - y0) * i / n : 0), r, col);
}
static void map_point(Machine *m, int p, int q, int *x, int *y) {
    const uint8_t *e = DSB(0xB74 + p * 48 + q * 3);
    *x = e[0] | (e[1] << 8); *y = e[2];
}

/* The map of the game (MAP.POL) with the places the knight has been: per
 * path a line in its sky colour, the gates seen (open: light, closed: red;
 * open also when the knight has the key) and the knight's star. */
static void render_mapped(Machine *m, uint32_t *px) {
    static const uint32_t mapcol[16] = {   /* MAP.POL colours as the game shows them in VGA (RGB) */
        0x000000, 0xC3C3A2, 0xB2A271, 0xA28241, 0x826100, 0x518220, 0x206182, 0x614120,
        0xC3E3E3, 0x8282C3, 0xE3E3E3, 0x00A2F3, 0x0000A2, 0xC30000, 0xE3C300, 0x82C341 };
    const uint8_t *img = m->jr_map + 4;
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < 320; x++) {
            int o = y * 40 + (x >> 3), bit = 7 - (x & 7), ci = 0;
            for (int p = 0; p < 4; p++) ci |= ((img[p * 8000 + o] >> bit) & 1) << p;
            px[y * 320 + x] = abgr(mapcol[ci]);
        }
    const uint32_t outline = abgr(0x413010);
    unsigned keys = *DSB(0xF4);
    /* lines: outline first, then the colour */
    for (int pass = 0; pass < 2; pass++)
        for (int p = 0; p < 16; p++) {
            uint16_t v = m->visited[p];
            uint32_t col = abgr(machine_area_rgb(m, p, 2));
            for (int q = 0; q < 16; q++) {
                if (!(v & (1u << q))) continue;
                int x, y; map_point(m, p, q, &x, &y);
                /* a place on its own (no visited neighbour on the path) is a dot */
                int alone = !(q > 0 && (v & (1u << (q - 1)))) && !(q < 15 && (v & (1u << (q + 1))));
                if (alone) dot(px, x, y, pass ? 0 : 1, pass ? col : outline);
                if (q < 15 && (v & (1u << (q + 1)))) {
                    int x2, y2; map_point(m, p, q + 1, &x2, &y2);
                    line(px, x, y, x2, y2, pass ? 0 : 1, pass ? col : outline);
                }
            }
        }
    /* gates at places the knight has been */
    for (int p = 0; p < 16; p++)
        for (int q = 0; q < 16; q++) {
            if (!(m->visited[p] & (1u << q))) continue;
            const uint8_t *e = DSB(0x6F4 + p * 64 + q * 4);
            if ((e[0] & 0xC0) != 0x80) continue;
            unsigned need = e[2];
            int open = !need || (keys & need) == need;
            int x, y; map_point(m, p, q, &x, &y);
            for (int d = -3; d <= 3; d++) {
                uint32_t c = abgr(open ? 0xF0F0E0 : 0xD02020);
                dot(px, x + d, y - 3, 0, c); dot(px, x + d, y + 3, 0, c);
                dot(px, x - 3, y + d, 0, c); dot(px, x + 3, y + d, 0, c);
            }
        }
    /* the knight: the star of the game's own map */
    int p = *DSB(0xF5) | (*DSB(0xF6) << 8), xpos = (int16_t)ds16(m, 0x10B);
    if (m->jr_marks && p >= 0 && p < 16 && xpos >= 0 && xpos < 16 * 320) {
        int x, y; map_point(m, p, xpos / 320, &x, &y);
        const uint8_t *s = m->jr_marks + 4;
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 16; c++) {
                int o = r * 2 + (c >> 3), bit = 7 - (c & 7);
                if (!((s[o] >> bit) & 1)) continue;
                int ci = 0;
                for (int pl = 0; pl < 4; pl++) ci |= ((s[32 + pl * 32 + o] >> bit) & 1) << pl;
                int X = x - 8 + c, Y = y - 8 + r;
                if (X >= 0 && X < 320 && Y >= 0 && Y < 200) px[Y * 320 + X] = abgr(mapcol[ci]);
            }
    }
    tabs(m, px, 190 - 1);
}

int machine_journal_render(Machine *m, uint32_t *px) {
    if (!m->journal) return 0;
    if (m->jr_tab == 2 && m->jr_map) { render_mapped(m, px); return 1; }
    const uint8_t *img = m->jr_scroll + 4;
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < 320; x++) {
            int o = y * 40 + (x >> 3), bit = 7 - (x & 7), ci = 0;
            for (int p = 0; p < 3; p++) ci |= ((img[p * 8000 + o] >> bit) & 1) << p;
            px[y * 320 + x] = jr_col[ci];
        }
    /* the parchment holds 8 lines of 20 characters (y 67-138); the tabs
     * and the page number go on the black above and below it */
    const int cx = 153;
    tabs(m, px, 26);
    int t = m->jr_tab, n = m->jr_count[t];
    const char *s = n ? m->jr_text[t][m->jr_page[t]] : t == 0 ? "No scrolls found yet." : "No wizard has told you anything yet.";
    int st[8], ln[8], k = wrap(s, 20, st, ln, 8);
    int y0 = 67 + (8 - k) * 9 / 2;
    for (int i = 0; i < k; i++) centred(m, px, cx, y0 + i * 9, s + st[i], ln[i], INK);
    if (n) {
        char foot[32];
        snprintf(foot, sizeof foot, n > 1 ? "< %d of %d >" : "%d of %d", m->jr_page[t] + 1, n);
        centred(m, px, cx, 162, foot, (int)strlen(foot), WHITE);
    }
    if (m->jr_map) centred(m, px, cx, 182, "</>: page  S/H/M  J: close", 26, DIM);
    else centred(m, px, cx, 182, "</>: page  S/H  J: close", 24, DIM);
    return 1;
}

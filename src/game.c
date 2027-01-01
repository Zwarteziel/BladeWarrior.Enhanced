/* Blade Warrior Enhanced - game profile for ZWZ.DOS.Enhanced.Core (see
 * core/game.h). GPL-3.0-or-later.
 *
 * Blade Warrior (Image Works, 1991). Command line: BLADE [CGA|EGA|VGA]; with
 * the adapter on it the game skips its adapter menu. The game waits for the
 * vertical retrace once per frame (Speed = Fast in its Options menu), so the
 * core sets the frame rate as the emulated monitor's refresh rate. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bw.h"
#include "bw_menu.h"
#include "game.h"
#include "host.h"

BwConfig BC;
BwState B;

/* SDL values the profile uses (SDL_Scancode, SDL_GamepadButton, SDL_Keymod),
 * so that it does not need the SDL headers (the test runner has no SDL) */
enum { SC_H = 11, SC_I = 12, SC_J = 13, SC_M = 16, SC_S = 22, SC_RETURN = 40, SC_ESCAPE = 41, SC_TAB = 43,
       SC_SPACE = 44, SC_F3 = 60, SC_F4 = 61, SC_F5 = 62, SC_RIGHT = 79, SC_LEFT = 80, SC_DOWN = 81, SC_UP = 82,
       SC_KP_ENTER = 88, SC_KP_4 = 92, SC_KP_6 = 94, SC_F1 = 58, SC_F12 = 69 };
enum { PAD_SOUTH = 0, PAD_EAST, PAD_WEST, PAD_NORTH, PAD_BACK, PAD_GUIDE, PAD_START, PAD_LSTICK, PAD_RSTICK,
       PAD_LB, PAD_RB, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT };
#define KMOD_CTRL 0x00C0
#define KMOD_ALT 0x0300
#define PB_LT 26
#define PB_RT 27

/* ------------------------------------------------------------------ settings */
static const char *area_names[AREA_PALETTES] = {"dos", "greyblue", "sepia", "greygreen", "red", "lavender", "green", "mauve", "rose", "blush"};
static int area_from_str(const char *v) {
    for (int i = 0; i < AREA_PALETTES; i++) if (!strcmp(v, area_names[i])) return i;
    if (!strcmp(v, "grijsblauw") || !strcmp(v, "blue")) return AREA_GREYBLUE;
    if (!strcmp(v, "groengrijs")) return AREA_GREYGREEN;
    if (!strcmp(v, "groen")) return AREA_GREEN;
    if (!strcmp(v, "paars") || !strcmp(v, "mauve")) return AREA_MAUVE;
    if (!strcmp(v, "roze") || !strcmp(v, "oudroze")) return AREA_ROSE;
    if (!strcmp(v, "blos") || !strcmp(v, "lichtroze")) return AREA_BLUSH;
    if (!strcmp(v, "rood")) return AREA_RED;
    if (!strcmp(v, "lavendel") || !strcmp(v, "purple")) return AREA_LAVENDER;
    if (!strcmp(v, "origineel") || !strcmp(v, "original")) return AREA_DOS;
    return -1;
}
static const char *instrument_names[ADL_INSTRUMENTS] = {"clarinet", "flute", "organ", "marimba"};
static int instrument_from_str(const char *v) {
    if (!strcmp(v, "flute") || !strcmp(v, "fluit")) return ADL_FLUTE;
    if (!strcmp(v, "organ") || !strcmp(v, "orgel")) return ADL_ORGAN;
    if (!strcmp(v, "marimba") || !strcmp(v, "houten-klok") || !strcmp(v, "woodblock")) return ADL_MARIMBA;
    return ADL_CLARINET;
}
static int on_off(const char *v) { return !(!strcmp(v, "off") || !strcmp(v, "0")); }
static const char *onoff(int v) { return v ? "on" : "off"; }

static void defaults(Config *c) {
    memset(&BC, 0, sizeof BC);
    BC.intro_cycles = 1200;
    BC.adapter = 3;
    BC.lightning = 1; BC.ltn_lo = 6; BC.ltn_hi = 20; BC.ltn_murk = 1; BC.murk_storm = 0;
    BC.area_colours = 1; BC.amiga_sprites = 1; BC.journal_map = 1;
    static const int def[4] = {AREA_GREYBLUE, AREA_SEPIA, AREA_GREYGREEN, AREA_RED};
    for (int i = 0; i < 16; i++) BC.area_of_path[i] = def[i % 4];
    BC.area_of_path[3] = BC.area_of_path[11] = AREA_GREYGREEN;   /* as on the Amiga */
    BC.area_of_path[1] = BC.area_of_path[9] = AREA_LAVENDER;
    BC.area_of_path[6] = BC.area_of_path[14] = AREA_GREEN;
    BC.area_of_path[4] = BC.area_of_path[12] = AREA_MAUVE;
    BC.area_of_path[2] = BC.area_of_path[10] = AREA_BLUSH;
    BC.instrument = ADL_CLARINET; BC.effects = 1; BC.thunder = 1;
    BC.music = 0;   /* off by default: the title theme is new, the original had no music */
    BC.click_once = 1;

    c->sound = 1;
    c->volume = 70;
    c->deadzone = 0.30f;
    c->pointer_speed = 1.0f;
    memset(c->pad, 0, sizeof c->pad);
    memset(c->pad_layer, 0, sizeof c->pad_layer);
    /* A is Ctrl: held with a direction of the left stick it gives the attacks
     * as on the keyboard (Ctrl + Up, Left, Right, Down) */
    strcpy(c->pad[PAD_SOUTH], "CTRL");
    strcpy(c->pad[PAD_WEST], "SPACE");         /* shoot (dragon flight) */
    strcpy(c->pad[PAD_EAST], "M");             /* map (on the menus, map and inventory: Esc) */
    strcpy(c->pad[PAD_NORTH], "I");            /* inventory */
    strcpy(c->pad[PAD_LB], "layer");
    strcpy(c->pad[PAD_RB], "ENTER");
    strcpy(c->pad_lt, "PGUP");                 /* enter gate / tower */
    strcpy(c->pad_rt, "SPACE");                /* shoot (dragon flight) */
    strcpy(c->pad[PAD_START], "ESC");
    strcpy(c->pad[PAD_BACK], "M");
    strcpy(c->pad[PAD_LSTICK], "I");
    strcpy(c->pad[PAD_RSTICK], "click");
    strcpy(c->pad[PAD_UP], "UP");
    strcpy(c->pad[PAD_DOWN], "DOWN");
    strcpy(c->pad[PAD_LEFT], "LEFT");
    strcpy(c->pad[PAD_RIGHT], "RIGHT");
    /* while LB is held: the ten spell slots */
    strcpy(c->pad_layer[PAD_NORTH], "F1");
    strcpy(c->pad_layer[PAD_WEST], "F2");
    strcpy(c->pad_layer[PAD_EAST], "F3");
    strcpy(c->pad_layer[PAD_SOUTH], "F4");
    strcpy(c->pad_layer[PAD_UP], "F5");
    strcpy(c->pad_layer[PAD_LEFT], "F6");
    strcpy(c->pad_layer[PAD_RIGHT], "F7");
    strcpy(c->pad_layer[PAD_DOWN], "F8");
    strcpy(c->pad_layer[PAD_RB], "F9");
    strcpy(c->pad_layer[PB_RT], "F10");
    strcpy(c->pad_layer[PB_LT], "I");
}

static void ini_write(FILE *f, const Config *c) {
    (void)c;
    char areas[256] = "";
    for (int i = 0; i < 16; i++) { strcat(areas, area_names[BC.area_of_path[i]]); if (i < 15) strcat(areas, ","); }
    fprintf(f,
        "; Speed of the start-up - the adapter menu, the Image Works logo and the\n"
        "; title screen - until the main menu appears, in cycles as in DOSBox (about\n"
        "; the number of instructions per millisecond). The title screen stays while\n"
        "; the game prepares the menu, so it lasts as long as on a PC of this speed:\n"
        "; 1200 as in DOSBox at 1200 cycles (about 20 s), 750 a turbo XT. 0 = full\n"
        "; speed. Esc (or Start on the gamepad) during the start-up switches to full\n"
        "; speed.\n"
        "intro_cycles=%g\n"
        "; Video adapter: vga, ega or cga starts the game with that adapter (the\n"
        "; game itself accepts it on its command line); menu shows the game's own\n"
        "; adapter menu at every start.\n"
        "adapter=%s\n"
        "; Lightning in the sky, as in the Amiga version: a sky colour flashes\n"
        "; white in short bursts while you walk outside. on or off.\n"
        "lightning=%s\n"
        "; Seconds between two bursts of lightning while Murk is far away: a\n"
        "; random time between the two numbers, e.g. 6-20 (or one number).\n"
        "lightning_pause=%g-%g\n"
        "; on = the storm grows when Murk comes near, as in the Amiga version: half\n"
        "; the pause within 6 steps of you, a burst every 1.5 - 4.5 s within 3\n"
        "; steps, and every 0.7 - 2 s when he is about to catch you. off = always\n"
        "; the pause above.\n"
        "lightning_murk=%s\n"
        "; on = the DOS game's own storm when Murk comes near: every half second\n"
        "; part of the sky and the moon turn white or dark blue. off = only the\n"
        "; lightning above (only with area_colours on in VGA).\n"
        "murk_storm=%s\n"
        "; Colours per area, as in the Amiga version: with VGA chosen in the\n"
        "; game's adapter menu, the night sky gets the colours of the Amiga\n"
        "; version, chosen by the path you walk on; going through a gate onto\n"
        "; another path blends into its colours. EGA and CGA keep their own\n"
        "; colours. Murk's hell also gets its Amiga colours. on or off.\n"
        "area_colours=%s\n"
        "; The palette for each of the 16 paths of the world (path 0 first; you\n"
        "; start on path 0): dos (the original blues), greyblue, sepia, greygreen,\n"
        "; red, lavender, green, mauve, rose or blush, separated by commas.\n"
        "area_palettes=%s\n"
        "; Ingredients in the colours of the Amiga version (the mandrake red\n"
        "; instead of white), with VGA chosen in the game, and the fully grown\n"
        "; spikes in line with the ground. on or off.\n"
        "amiga_sprites=%s\n"
        "; The map in the journal (J, then M): the places you have been and the\n"
        "; gates you have seen. on = shown, and the places visited are kept per\n"
        "; save game in mapped.log (next to this file); off = no map, no log.\n"
        "journal_map=%s\n"
        "; Instrument for the AdLib sound: clarinet (hollow, woody), flute (soft,\n"
        "; almost a pure tone), organ (full and calm) or marimba (struck wood, dies away)\n"
        "instrument=%s\n"
        "; New sound effects for the AdLib sound, after the Amiga version: a swish\n"
        "; for every sword swing (silent in DOS) and struck-metal sounds when you hit\n"
        "; an enemy or an enemy hits you (instead of the short tunes), and the sound\n"
        "; of a bag when you pick something up. on or off\n"
        "effects=%s\n"
        "; Thunder after the lightning (lightning=on) for the AdLib sound: a far\n"
        "; rumble, or a crack and a heavy rumble right after the flash when Murk is\n"
        "; near. on or off\n"
        "thunder=%s\n"
        "; Music at start-up and in the main menu: a title theme for the OPL3 (Sound\n"
        "; Blaster Pro 2 / 16), written for Blade Warrior Enhanced: the original\n"
        "; game had no music. Also in the game's Options menu. on or off\n"
        "music=%s\n"
        "; 1 = one mouse click, gamepad click or press of Enter does one thing,\n"
        ";     however long it is held. The original acts on every frame in which\n"
        ";     the button or key is down, so one press could change an option\n"
        ";     several times.\n"
        "; 0 = as the original.\n"
        "click_once=%d\n",
        BC.intro_cycles, BC.adapter == 1 ? "cga" : BC.adapter == 2 ? "ega" : BC.adapter == 3 ? "vga" : "menu",
        onoff(BC.lightning), BC.ltn_lo, BC.ltn_hi, onoff(BC.ltn_murk), onoff(BC.murk_storm), onoff(BC.area_colours), areas,
        onoff(BC.amiga_sprites), onoff(BC.journal_map), instrument_names[BC.instrument], onoff(BC.effects),
        onoff(BC.thunder), onoff(BC.music), BC.click_once);
}

static int ini_read(Config *c, const char *k, const char *v) {
    char lv[512]; size_t i = 0;
    for (; v[i] && i + 1 < sizeof lv; i++) lv[i] = (char)tolower((unsigned char)v[i]);
    lv[i] = 0;
    if (!strcmp(k, "intro_cycles")) { BC.intro_cycles = atof(v); if (BC.intro_cycles < 0) BC.intro_cycles = 0; if (BC.intro_cycles > 0 && BC.intro_cycles < 100) BC.intro_cycles = 100; }
    else if (!strcmp(k, "cycles")) {   /* versions before 1.3: the speed in cycles */
        double cy = atof(v); if (cy < 100) cy = 100; if (cy > 100000) cy = 100000;
        c->mips = cy / 1000.0;
    }
    else if (!strcmp(k, "adapter")) BC.adapter = !strcmp(lv, "cga") ? 1 : !strcmp(lv, "ega") ? 2 : !strcmp(lv, "vga") ? 3 : 0;
    else if (!strcmp(k, "lightning")) {
        BC.lightning = on_off(lv);
        if (!strcmp(lv, "storm")) { BC.ltn_lo = 2; BC.ltn_hi = 10; }   /* 0.4.0 */
        if (!strcmp(lv, "rare")) { BC.ltn_lo = 6; BC.ltn_hi = 20; }
    }
    else if (!strcmp(k, "lightning_pause")) {
        double a = 0, b = 0; int n = sscanf(v, "%lf-%lf", &a, &b);
        if (n == 1) b = a;
        if (n >= 1) { if (a < 0.5) a = 0.5; if (b < a) b = a; if (b > 600) b = 600; BC.ltn_lo = a; BC.ltn_hi = b; }
    }
    else if (!strcmp(k, "lightning_murk")) BC.ltn_murk = on_off(lv);
    else if (!strcmp(k, "murk_storm")) BC.murk_storm = on_off(lv);
    else if (!strcmp(k, "area_colours") || !strcmp(k, "area_colors")) BC.area_colours = on_off(lv);
    else if (!strcmp(k, "area_palettes")) {
        char buf[512]; snprintf(buf, sizeof buf, "%s", lv);
        int n = 0;
        for (char *tok = strtok(buf, ", "); tok && n < 16; tok = strtok(NULL, ", "), n++) { int a = area_from_str(tok); if (a >= 0) BC.area_of_path[n] = a; }
    }
    else if (!strcmp(k, "amiga_sprites")) BC.amiga_sprites = on_off(lv);
    else if (!strcmp(k, "journal_map")) BC.journal_map = on_off(lv);
    else if (!strcmp(k, "instrument")) BC.instrument = instrument_from_str(lv);
    else if (!strcmp(k, "effects")) BC.effects = on_off(lv);
    else if (!strcmp(k, "thunder")) BC.thunder = on_off(lv);
    else if (!strcmp(k, "music")) BC.music = on_off(lv);
    else if (!strcmp(k, "click_once")) BC.click_once = atoi(v) != 0;
    else if (!strcmp(k, "mouse")) { /* versions before 1.3 ([controls] mouse=): the mouse is always on */ }
    else return 0;
    return 1;
}

static void build_args(const Config *c, int joy, char *out, size_t n) {
    (void)c; (void)joy;
    snprintf(out, n, "%s", BC.adapter == 1 ? "CGA" : BC.adapter == 2 ? "EGA" : BC.adapter == 3 ? "VGA" : "");
}

/* ------------------------------------------------------------------ start */
/* the settings that work at once, at the start and after a change in the menu */
static void settings_apply(Machine *m) {
    B.lightning = BC.lightning;
    B.ltn_pause_lo = BC.ltn_lo * 1000; B.ltn_pause_hi = BC.ltn_hi * 1000; B.ltn_murk = BC.ltn_murk; B.murk_storm = BC.murk_storm;
    B.area_colours = BC.area_colours; memcpy(B.area_of_path, BC.area_of_path, sizeof B.area_of_path);
    bw_set_amiga_sprites(m, BC.amiga_sprites);
    B.map_log = BC.journal_map;
    B.music_on = BC.music;
    /* Enter (and keypad Enter) acts once per press; Ctrl too on the menus (frame) */
    m->mouse_click_once = BC.click_once;
    m->key_once[0] = BC.click_once ? 0x1C : 0; m->key_once[1] = BC.click_once ? 0x11C : 0;
    if (!BC.click_once) m->key_once[2] = m->key_once[3] = 0;
}

static int sound_closed;   /* the program started with sound=off */
static void start(Machine *m, const Config *c) {
    memset(&B, 0, sizeof B);
    B.sky_flash_ci = -1; B.area_cur = -1; B.murk_dist = -1;
    settings_apply(m);
    /* the adapter on the command line: the game skips its adapter menu */
    const uint8_t *tail = m->mem + ((uint32_t)m->psp_seg << 4) + 0x80;
    for (int i = 1; i <= tail[0] && i < 127; i++) if (tail[i] != ' ') { B.adapter_given = 1; break; }
    /* Blade Warrior resets the mouse driver after every menu choice */
    m->mouse_keep_on_reset = 1;
    if (BC.intro_cycles > 0) { B.intro_ips = BC.intro_cycles / 1000.0; B.intro_phase = 1; m->phase_ips = B.intro_ips; }
    /* the sound: the game's speaker tones on the AdLib (sound=adlib) or on the
     * PC speaker (sound=speaker) */
    sound_closed = c->sound == 0;
    if (m->audio_rate > 0) machine_set_speaker_mode(m, c->sound == 3 ? 0 : 1);
    B.adl_instr = BC.instrument;
    B.spk_mode_seen = m->spk_mode;
    if (m->audio_rate > 0) bw_adl_patch(m);
    bw_set_effects(m, BC.effects);
    bw_set_thunder(m, BC.thunder);
}

/* a setting changed in the settings menu (the game waits while it is open) */
static void menu_changed(Machine *m, const char *section, const char *key) {
    if (strcmp(section, "game")) return;
    settings_apply(m);
    if (!strcmp(key, "sound") && m->audio_rate > 0) machine_set_speaker_mode(m, host_config()->sound == 3 ? 0 : 1);
    else if (!strcmp(key, "instrument")) bw_set_instrument(m, BC.instrument);
    else if (!strcmp(key, "effects")) bw_set_effects(m, BC.effects);
    else if (!strcmp(key, "thunder")) bw_set_thunder(m, BC.thunder);
    else if (!strcmp(key, "music")) { bw_music_line(m); bw_music_update(m); }
}
static const char *menu_note(const char *section, const char *key, const char *value) {
    if (sound_closed && !strcmp(section, "game") && !strcmp(key, "sound") && strcmp(value, "off")) return "after a restart";
    return NULL;
}

/* ------------------------------------------------------------------ hooks */
static void int_event(Machine *m, int intno, uint16_t ax) {
    if (intno == 0x10 && (ax >> 8) == 0x00) bw_intro_event(m, 0);   /* a video mode set */
    if (intno == 0x33) {
        bw_intro_event(m, 1);
        B.game_ds = m->cpu.s[DS];   /* the game calls the mouse driver with its own data segment */
    }
}

/* Save games: "NAME.gam"; the name (upper case) into out. 0 = a save game. */
static int gam_name(const char *path, char *out, size_t outsz) {
    const char *b = path;
    for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    size_t l = strlen(b);
    if (l < 5 || l > 12) return -1;
    const char *e = b + l - 4;
    if (!(e[0] == '.' && toupper((unsigned char)e[1]) == 'G' && toupper((unsigned char)e[2]) == 'A' && toupper((unsigned char)e[3]) == 'M')) return -1;
    if (out) { size_t n = 0; for (const char *p = b; p < e && n + 1 < outsz; p++) out[n++] = (char)toupper((unsigned char)*p); out[n] = 0; }
    return 0;
}
static int strstr_ci(const char *s, const char *t) {
    for (; *s; s++) { size_t i = 0; while (t[i] && s[i] && tolower((unsigned char)s[i]) == t[i]) i++; if (!t[i]) return 1; }
    return 0;
}
static void file_event(Machine *m, int kind, const char *path, unsigned requested, unsigned done) {
    (void)m;
    if (kind == FILE_OPENED && gam_name(path, NULL, 0) < 0 && strstr_ci(path, "mike.dat")) memset(B.visited, 0, sizeof B.visited);   /* a new game */
    if ((kind == FILE_READ || kind == FILE_WRITTEN) && requested == 0x50F && done == requested && gam_name(path, B.gam_name, sizeof B.gam_name) == 0)
        B.gam_event = kind == FILE_WRITTEN ? 1 : 2;   /* a game saved / loaded */
}

static void addr_hook(Machine *m, int k) { bw_menu_hook(m, k); }

static int monitor_ega(Machine *m) { return m->stat_dac == 0; }   /* VGA once the game sets VGA colours */

/* the left stick moves the pointer on the screens with one: until the main
 * menu has appeared, and on the menus, map, inventory, laboratory, trade
 * screen and tower; in the world it is the arrow keys */
static int stick_pointer(Machine *m) {
    (void)m;
    if (B.journal) return 0;
    return !B.menu_reached || bw_menu_screen() || B.screen == SCREEN_TOWER;
}

static int paused(Machine *m) { (void)m; return B.journal; }

static int overlay(Machine *m, uint32_t *rgba, int *w, int *h) {
    if (!B.journal || !bw_journal_render(m, rgba)) return 0;
    *w = 320; *h = 200;
    return 1;
}

static void title(Machine *m, char *buf, size_t n) {
    buf[0] = 0;
    int pp, pl, mp, ml, md;
    if (B.show_position && bw_position(m, &pp, &pl, &mp, &ml, &md)) {
        int k = snprintf(buf, n, "path %d, place %d  |  Murk: path %d, place %d", pp, pl, mp, ml);
        if (md >= 0 && md < 99 && k > 0 && (size_t)k < n) snprintf(buf + k, n - (size_t)k, ", %d steps away", md);
    }
}

/* the places visited, kept per save game in mapped.log (so that the save
 * games stay as the game makes them). They are read with journal_map=off
 * too, so that it can be switched on at any time without losing any. */
static int log_get(const char *section, const char *key, char *out, size_t outsz) {
    char path[1300]; host_path("mapped.log", path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512], cur[64] = ""; int found = 0;
    while (!found && fgets(line, sizeof line, f)) {
        char *t = line; while (isspace((unsigned char)*t)) t++;
        char *e = t + strlen(t); while (e > t && isspace((unsigned char)e[-1])) *--e = 0;
        if (*t == '[') { snprintf(cur, sizeof cur, "%s", t + 1); char *x = strchr(cur, ']'); if (x) *x = 0; continue; }
        char *eq = strchr(t, '=');
        if (!eq || *t == ';' || strcmp(cur, section)) continue;
        *eq = 0;
        char *k = t; char *ke = eq; while (ke > k && isspace((unsigned char)ke[-1])) *--ke = 0;
        if (!strcmp(k, key)) { char *v = eq + 1; while (isspace((unsigned char)*v)) v++; snprintf(out, outsz, "%s", v); found = 1; }
    }
    fclose(f);
    return found;
}
static void map_log_update(void) {
    if (!B.gam_event) return;
    if (B.gam_event == 1 && !B.map_log) { B.gam_event = 0; return; }
    if (B.gam_event == 1) {
        char hex[80]; for (int i = 0; i < 16; i++) snprintf(hex + i * 4, 5, "%04x", B.visited[i]);
        host_ini_set_file("mapped.log", "mapped", B.gam_name, hex);
    } else {
        char hex[128] = "";
        memset(B.visited, 0, sizeof B.visited);
        if (log_get("mapped", B.gam_name, hex, sizeof hex) && strlen(hex) >= 64)
            for (int i = 0; i < 16; i++) { char h[5] = {hex[i * 4], hex[i * 4 + 1], hex[i * 4 + 2], hex[i * 4 + 3], 0}; B.visited[i] = (uint16_t)strtoul(h, NULL, 16); }
    }
    B.gam_event = 0;
}

/* M or Esc on the map and I or Esc on the inventory go back to the world,
 * as a mouse click does: a click in the bottom left corner, where nothing is
 * chosen; the pointer goes back to where it was. The key itself does not
 * reach the game (an Esc would open the main menu once back in the world).
 * I or J on the map and M or J on the inventory go back the same way and
 * then open that screen (the inventory, the map or the journal). Timed in
 * emulated time. */
static struct { int clicking; double click_end, pending_until, release_at; int x, y, pending; } kb;
static int key_back_click(Machine *m, int sc) {
    int scr = B.screen;
    int back = (scr == SCREEN_MAP && (sc == SC_M || sc == SC_ESCAPE)) || (scr == SCREEN_INVENTORY && (sc == SC_I || sc == SC_ESCAPE));
    int go = (scr == SCREEN_MAP && (sc == SC_I || sc == SC_J)) || (scr == SCREEN_INVENTORY && (sc == SC_M || sc == SC_J));
    if (!back && !go) return 0;
    if (kb.clicking) return 1;
    kb.x = m->mouse_x; kb.y = m->mouse_y;
    machine_mouse_abs(m, 0.005, 0.995);
    kb.clicking = 1; host_mouse_buttons(1);
    kb.click_end = m->time_us + 150000;
    if (go) { kb.pending = sc; kb.pending_until = m->time_us + 3e6; }
    return 1;
}
static void key_back_click_update(Machine *m) {
    double now = m->time_us;
    if (kb.release_at > 0 && now >= kb.release_at) {
        host_send_key(kb.pending == SC_I ? 0x17 : 0x32, 0);
        kb.release_at = 0; kb.pending = 0;
    }
    if (kb.clicking && now >= kb.click_end) {
        kb.clicking = 0; host_mouse_buttons(0);
        m->mouse_x = kb.x; m->mouse_y = kb.y;
    }
    /* the next screen, once the world is back */
    if (kb.pending && kb.release_at <= 0 && !kb.clicking) {
        if (now > kb.pending_until) { kb.pending = 0; return; }
        if (B.screen != SCREEN_OTHER || !B.sky_visible) return;
        if (kb.pending == SC_J) { if (bw_journal_open(m)) kb.pending = 0; }
        else { host_send_key(kb.pending == SC_I ? 0x17 : 0x32, 1); kb.release_at = now + 100000; }   /* held for 100 ms */
    }
}

static int stick_pointer(Machine *m);
static void frame(Machine *m) {
    if (m->spk_mode != B.spk_mode_seen) bw_speaker_mode_changed(m);
    /* on the screens with a pointer Ctrl chooses, on every frame it is down:
     * there it acts once per press too (in the world it is held for attacks) */
    if (BC.click_once) {
        int menu = stick_pointer(m);
        m->key_once[2] = menu ? 0x1D : 0; m->key_once[3] = menu ? 0x11D : 0;
    }
    bw_sfx_poll(m);
    bw_music_update(m);
    key_back_click_update(m);
    map_log_update();
    if (B.music_changed) {   /* Music toggled in the game's Options menu: keep it */
        B.music_changed = 0; BC.music = B.music_on;
        host_ini_set("game", "music", B.music_on ? "on" : "off");
    }
    static int last_phase = -1;
    if (B.intro_phase != last_phase) { last_phase = B.intro_phase; host_title(); }
}

static void end_intro_now(Machine *m) { bw_end_intro(m); host_status("Start-up at full speed"); }

static int key(Machine *m, int sc, int down, int repeat, int mods) {
    int ctrl = (mods & KMOD_CTRL) != 0;
    if (ctrl && sc == SC_F3) {
        if (down && !repeat) {
            B.show_position = !B.show_position;
            host_status(B.show_position ? "Position shown in the title bar (Ctrl+F3 hides it)" : "Position hidden");
            host_send_key(0x1D, 0);
        }
        return 1;
    }
    if (ctrl && sc == SC_F4) {
        if (down && !repeat) {
            Config *c = host_config();
            if (m->audio_rate <= 0 || !c) host_status("Sound is off (sound= in the ini file)");
            else {
                c->sound = c->sound == 3 ? 1 : 3;
                machine_set_speaker_mode(m, c->sound == 3 ? 0 : 1);
                host_ini_set("game", "sound", c->sound == 3 ? "speaker" : "adlib");
                host_status(c->sound == 3 ? "Sound: PC speaker (saved)" : "Sound: AdLib (saved)");
            }
            host_send_key(0x1D, 0);
        }
        return 1;
    }
    if (ctrl && sc == SC_F5) {   /* as in versions before 1.3 (the core's key is Ctrl+F1) */
        if (down && !repeat) { host_toggle_monitor(); host_send_key(0x1D, 0); }
        return 1;
    }
    if (sc == SC_ESCAPE && B.intro_phase == 1) {
        if (down && !repeat) end_intro_now(m);
        return 1;
    }
    if (B.journal) {
        /* the journal is open: its keys; key releases still go to the game
         * so that nothing stays held, and the frontend's own keys (F11, F12,
         * Ctrl+F-keys, Alt+Enter) still work */
        if (!down) return 0;
        if ((sc >= SC_F1 && sc <= SC_F12) || (sc == SC_RETURN && (mods & KMOD_ALT))) return 0;
        switch (sc) {
        case SC_LEFT: case SC_KP_4: bw_journal_key(JOURNAL_LEFT); break;
        case SC_RIGHT: case SC_KP_6: case SC_SPACE: bw_journal_key(JOURNAL_RIGHT); break;
        case SC_S: bw_journal_key(JOURNAL_SCROLLS); break;
        case SC_H: bw_journal_key(JOURNAL_HINTS); break;
        case SC_M: bw_journal_key(JOURNAL_MAPPED); break;
        case SC_TAB: case SC_DOWN: bw_journal_key(JOURNAL_TAB); break;
        case SC_UP: bw_journal_key(JOURNAL_TAB_BACK); break;
        case SC_J: case SC_ESCAPE: case SC_RETURN: case SC_KP_ENTER:
            if (!repeat) bw_journal_close();
            break;
        default: break;
        }
        return 1;
    }
    if (down && !repeat && sc == SC_J && bw_journal_open(m)) return 1;
    if (down && !repeat && key_back_click(m, sc)) return 1;
    if (!down && (sc == SC_M || sc == SC_I || sc == SC_J || sc == SC_ESCAPE) && (kb.clicking || kb.pending)) return 1;
    return 0;
}

static int pad(Machine *m, int b, int down) {
    static int btn_esc;
    if (b == PAD_START && B.intro_phase == 1) {
        if (down) end_intro_now(m);
        return 1;
    }
    /* the journal: d-pad left/right pages, up/down switches between scrolls
     * and hints, B or Back closes it */
    if (B.journal) {
        if (down) switch (b) {
            case PAD_LEFT: bw_journal_key(JOURNAL_LEFT); break;
            case PAD_RIGHT: bw_journal_key(JOURNAL_RIGHT); break;
            case PAD_DOWN: bw_journal_key(JOURNAL_TAB); break;
            case PAD_UP: bw_journal_key(JOURNAL_TAB_BACK); break;
            case PAD_EAST: case PAD_BACK: case PAD_START: bw_journal_close(); break;
            default: break;
        }
        return 1;
    }
    /* A on the screens with a pointer clicks there (the game would see its
     * Ctrl + Down as a choice on every frame); in the world it is the attack */
    static int a_click;
    if (b == PAD_SOUTH && !host_pad_layer() && (down ? stick_pointer(m) : a_click)) {
        a_click = down;
        host_mouse_buttons(down ? 1 : 0);
        return 1;
    }
    /* B on the menus, map, inventory, laboratory and trade screen is Esc */
    if (b == PAD_EAST && !host_pad_layer() && (down ? bw_menu_screen() : btn_esc)) {
        if (down) {
            if (key_back_click(m, SC_ESCAPE)) return 1;
            btn_esc = 1; host_send_key(0x01, 1);
        } else { btn_esc = 0; host_send_key(0x01, 0); }
        return 1;
    }
    /* a button set to M, I or J goes the way of those keys: on the map and
     * the inventory back to the world (and on to the other screen), J opens
     * the journal */
    static uint32_t taken;   /* buttons whose press was used here: their release too */
    if (b >= 0 && b < 32) {
        if (!down && (taken >> b & 1)) { taken &= ~(1u << b); return 1; }
        Config *c = host_config();
        if (down && c) {
            const char *v = host_pad_layer() && c->pad_layer[b][0] ? c->pad_layer[b] : c->pad[b];
            int sc = !strcmp(v, "M") || !strcmp(v, "m") ? SC_M : !strcmp(v, "I") || !strcmp(v, "i") ? SC_I : !strcmp(v, "J") || !strcmp(v, "j") ? SC_J : 0;
            if (sc && ((sc == SC_J && bw_journal_open(m)) || key_back_click(m, sc))) { taken |= 1u << b; return 1; }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ profile */
const GameInfo GAME = {
    .name = "Blade Warrior Enhanced",
    .short_name = "bladewar",
    .exe = {"BLADE.EXE", NULL},
    .files_hint = " and the EGA and CGA folders",
    .original = "Blade Warrior (1991)",
    .ega_monitor = 1,
    .args_example = "VGA",
    .default_mips = 40,
    .default_fps = 27,
    .frame_by_retrace = 1,
    .fps_step = 1,
    .pad_style = PAD_ACTION,
    .mouse_absolute = 1,
    .audio_tick_hz = 4000,
    .mips_help =
        "; Speed of the emulated PC, in million instructions per second (40 is about\n"
        "; 40000 cycles in DOSBox). With a frame rate set, this only needs to be high\n"
        "; enough for every frame (40 is plenty; the emulator sleeps while the game\n"
        "; waits for the next frame). With frame_rate=0 it sets the speed of the\n"
        "; game: 0.75 is about a turbo XT, 1.2 a 286; Ctrl+F11 / Ctrl+F12 then change it.\n",
    .fps_help =
        "; Speed of the game, in frames per second. Blade Warrior moves everything a\n"
        "; fixed step per frame, and with Speed = Fast in its Options menu it shows\n"
        "; one frame per refresh of the monitor. Blade Warrior Enhanced gives the\n"
        "; emulated monitor this refresh rate and runs the PC fast enough for every\n"
        "; frame, so the game runs at a steady speed without the slowdowns of a slow PC.\n"
        ";   20  about the average speed of a turbo XT (750 cycles in DOSBox)\n"
        ";   25  about the average speed of a 286 (1200 cycles), close to the Amiga\n"
        ";   27  the default: a little livelier\n"
        ";   70  the speed on a fast PC with a VGA card (70 Hz)\n"
        ";   0   as the original: a 70 Hz monitor and a PC as fast as 'mips', so\n"
        ";       the speed depends on how busy the screen is\n"
        "; Ctrl+F11 / Ctrl+F12 make it slower / faster while playing (saved here).\n",
    .sound_help =
        "; The sound effects of the game were made for the PC speaker.\n"
        ";   adlib    every tone is played on an AdLib card (FM synthesis) with a\n"
        ";            softer instrument; the game never had AdLib sound, this is a\n"
        ";            new interpretation of the same effects\n"
        ";   speaker  the PC speaker, as in 1991\n"
        ";   off      no sound\n"
        "; Ctrl+F4 switches between adlib and speaker while playing (saved here).\n"
        "; The game's own Options menu can also switch the sound off.\n",
    .pad_help =
        "; The attacks of the manual: CTRL+UP overhead slash, CTRL+LEFT low slash,\n"
        "; CTRL+RIGHT high thrust, CTRL+DOWN low thrust. A=CTRL: hold A and push the\n"
        "; left stick for these, as on the keyboard. A button set to M, I or J\n"
        "; works as those keys (on the map and the inventory too). B is Esc on the menus, the\n"
        "; map and the inventory. On the menus, the map, the inventory, the\n"
        "; laboratory and the trade screen the left stick moves the pointer and A\n"
        "; clicks.\n",
    .pad_layer_help = " By default the ten spell\n; slots (F1 - F10) that you fill in the laboratory.",
    .menu = bw_menu,
    .menu_theme = "custom",
    .menu_custom = bw_menu_custom,
    .menu_actions = bw_menu_actions,
    .menu_changed = menu_changed,
    .menu_note = menu_note,
    .defaults = defaults,
    .start = start,
    .monitor_ega = monitor_ega,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
    .key = key,
    .pad = pad,
    .stick_pointer = stick_pointer,
    .paused = paused,
    .frame = frame,
    .title = title,
    .overlay = overlay,
    .palette = bw_palette,
    .addr_hook = addr_hook,
    .audio_tick = bw_audio_tick,
    .int_event = int_event,
    .file_event = file_event,
    .speaker_to_opl = bw_speaker_to_opl,
    .audio = &bw_music_audio,
};

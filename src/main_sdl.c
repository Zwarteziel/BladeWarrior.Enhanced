/* Blade Warrior Enhanced - SDL3 frontend.
 * Runs the original Blade Warrior (Image Works, 1991) for MS-DOS in a
 * purpose-built PC emulation layer (taken from SWOTL Enhanced), with modern
 * display scaling, the CRT shaders of DOSBox Staging and gamepad support.
 * GPL-3.0-or-later. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "machine.h"
#include "music.h"
#include "hle.h"
#include "crt_gl.h"

#define APP_NAME "Blade Warrior Enhanced"
#include "version.h"
#define INI_NAME "bladewar-enhanced.ini"
#define GAME_EXE "BLADE.EXE"

/* ------------------------------------------------------------------ config */
enum { MON_AUTO = 0, MON_EGA, MON_VGA };

/* gamepad buttons we map: the SDL buttons plus the two triggers */
enum { PB_LT = SDL_GAMEPAD_BUTTON_COUNT, PB_RT, PB_COUNT };

typedef struct {
    char gamedir[1024];
    double cycles;       /* emulated instructions per millisecond, as DOSBox 'cycles' */
    double frame_rate;   /* steady frames per second (retrace rate); 0 = as the original */
    int frame_pacing;    /* 1 = the frame rate fitted to the monitor (each frame shown equally long) */
    double intro_cycles; /* speed of the start-up (logo, title screen); 0 = full speed */
    int adapter;         /* 0 = the game's adapter menu, 1 CGA, 2 EGA, 3 VGA */
    int fullscreen;
    int width, height;
    int scale_mode;      /* 0 nearest, 1 linear, 2 sharp */
    int aspect;          /* 1 = 4:3 */
    int integer_only;
    int shader;          /* SHADER_* */
    int monitor;         /* MON_* */
    int white_point;     /* kelvin for the CRT colours, 0 = as the monitor */
    int lightning;       /* 0 off, 1 on */
    int area_colours;    /* 1 = Amiga colours per path (VGA only) */
    int amiga_sprites;   /* 1 = ingredients in their Amiga colours (VGA only) */
    int journal_map;     /* 1 = the journal's map, with the places visited kept in mapped.log */
    int area_of_path[16];
    double ltn_lo, ltn_hi; /* seconds between bursts while Murk is far */
    int ltn_murk;        /* 1 = more lightning when Murk comes near */
    int murk_storm;      /* 1 = the DOS game's own sky flicker when Murk is near */
    int renderer_sdl;
    int sound;           /* 0 off, 1 AdLib, 2 PC speaker */
    int instrument;      /* ADL_* */
    int effects;         /* 1 = new AdLib effects: sword swing, hitting an enemy */
    int thunder;         /* 1 = thunder after the lightning (AdLib) */
    int music;           /* 1 = the title theme at start-up and in the main menu */
    int volume;
    int mouse;           /* 1 = Windows mouse drives the game's pointer */
    int click_once;      /* 1 = a mouse click acts once, however long it is held */
    float deadzone;
    float pointer_speed; /* right stick pointer speed */
    char pad[PB_COUNT][32];
    char pad_lb[PB_COUNT][32];  /* second layer: while LB is held */
} Config;

static const char *pad_names[PB_COUNT] = {
    "a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick",
    "lb", "rb", "dpad_up", "dpad_down", "dpad_left", "dpad_right",
    "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad",
    "misc2", "misc3", "misc4", "misc5", "misc6", "lt", "rt"};

/* order in which buttons are written to the ini file */
static const int pad_order[] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, PB_LT, PB_RT,
    SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1};

static void config_defaults(Config *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->cycles = 40000;
    cfg->frame_rate = 27;
    cfg->frame_pacing = 1;
    cfg->intro_cycles = 1200;
    cfg->adapter = 3;
    cfg->width = 1280; cfg->height = 960;
    cfg->scale_mode = 2;
    cfg->aspect = 1;
    cfg->shader = SHADER_CRT_AUTO;
    cfg->monitor = MON_AUTO;
    cfg->lightning = 1;
    cfg->area_colours = 1;
    cfg->amiga_sprites = 1;
    cfg->journal_map = 1;
    { static const int def[4] = {AREA_GREYBLUE, AREA_SEPIA, AREA_GREYGREEN, AREA_RED}; for (int i = 0; i < 16; i++) cfg->area_of_path[i] = def[i % 4];
      cfg->area_of_path[3] = cfg->area_of_path[11] = AREA_GREYGREEN;   /* as on the Amiga */
      cfg->area_of_path[1] = cfg->area_of_path[9] = AREA_LAVENDER;
      cfg->area_of_path[6] = cfg->area_of_path[14] = AREA_GREEN;
      cfg->area_of_path[4] = cfg->area_of_path[12] = AREA_MAUVE;
      cfg->area_of_path[2] = cfg->area_of_path[10] = AREA_BLUSH; }
    cfg->ltn_lo = 6; cfg->ltn_hi = 20; cfg->ltn_murk = 1; cfg->murk_storm = 0; cfg->effects = 1; cfg->thunder = 1; cfg->music = 1;
    cfg->sound = 1;
    cfg->volume = 70;
    cfg->mouse = 1;
    cfg->click_once = 1;
    cfg->deadzone = 0.30f;
    cfg->pointer_speed = 1.0f;
    /* the four attacks of the manual on the face buttons, arranged like the
     * cursor keys they are made with: Y = up, X = left, B = right, A = down */
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_NORTH], "CTRL+UP");      /* overhead slash */
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_WEST], "CTRL+LEFT");     /* low slash */
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_EAST], "CTRL+RIGHT");    /* high thrust */
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_SOUTH], "CTRL+DOWN");    /* low thrust */
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER], "layer");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER], "ENTER");
    strcpy(cfg->pad[PB_LT], "PGUP");                            /* enter gate / tower */
    strcpy(cfg->pad[PB_RT], "SPACE");                           /* shoot (dragon flight) */
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_START], "ESC");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_BACK], "M");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_LEFT_STICK], "I");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_RIGHT_STICK], "click");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_DPAD_UP], "UP");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_DPAD_DOWN], "DOWN");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_DPAD_LEFT], "LEFT");
    strcpy(cfg->pad[SDL_GAMEPAD_BUTTON_DPAD_RIGHT], "RIGHT");
    /* while LB is held: the ten spell slots */
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_NORTH], "F1");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_WEST], "F2");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_EAST], "F3");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_SOUTH], "F4");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_DPAD_UP], "F5");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_DPAD_LEFT], "F6");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_DPAD_RIGHT], "F7");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_DPAD_DOWN], "F8");
    strcpy(cfg->pad_lb[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER], "F9");
    strcpy(cfg->pad_lb[PB_RT], "F10");
    strcpy(cfg->pad_lb[PB_LT], "I");
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static int shader_from_str(const char *v) {
    if (!SDL_strcasecmp(v, "crt-auto") || !SDL_strcasecmp(v, "crt") || !strcmp(v, "1")) return SHADER_CRT_AUTO;
    if (!SDL_strcasecmp(v, "crt-1080p")) return SHADER_CRT_1080P;
    if (!SDL_strcasecmp(v, "crt-1440p")) return SHADER_CRT_1440P;
    if (!SDL_strcasecmp(v, "crt-4k")) return SHADER_CRT_4K;
    return SHADER_NONE;
}
static const char *shader_to_str(int sh) {
    switch (sh) {
    case SHADER_CRT_AUTO: return "crt-auto";
    case SHADER_CRT_1080P: return "crt-1080p";
    case SHADER_CRT_1440P: return "crt-1440p";
    case SHADER_CRT_4K: return "crt-4k";
    default: return "none";
    }
}
static const char *monitor_to_str(int m) { return m == MON_EGA ? "ega" : (m == MON_VGA ? "vga" : "auto"); }

static const char *area_names[AREA_PALETTES] = {"dos", "greyblue", "sepia", "greygreen", "red", "lavender", "green", "mauve", "rose", "blush"};
static int area_from_str(const char *v) {
    for (int i = 0; i < AREA_PALETTES; i++) if (!SDL_strcasecmp(v, area_names[i])) return i;
    if (!SDL_strcasecmp(v, "grijsblauw") || !SDL_strcasecmp(v, "blue")) return AREA_GREYBLUE;
    if (!SDL_strcasecmp(v, "groengrijs")) return AREA_GREYGREEN;
    if (!SDL_strcasecmp(v, "groen")) return AREA_GREEN;
    if (!SDL_strcasecmp(v, "paars") || !SDL_strcasecmp(v, "mauve")) return AREA_MAUVE;
    if (!SDL_strcasecmp(v, "roze") || !SDL_strcasecmp(v, "oudroze")) return AREA_ROSE;
    if (!SDL_strcasecmp(v, "blos") || !SDL_strcasecmp(v, "lichtroze")) return AREA_BLUSH;
    if (!SDL_strcasecmp(v, "rood")) return AREA_RED;
    if (!SDL_strcasecmp(v, "lavendel") || !SDL_strcasecmp(v, "purple")) return AREA_LAVENDER;
    if (!SDL_strcasecmp(v, "origineel") || !SDL_strcasecmp(v, "original")) return AREA_DOS;
    return -1;
}

static const char *instrument_names[ADL_INSTRUMENTS] = {"clarinet", "flute", "organ", "marimba"};
static int instrument_from_str(const char *v) {
    if (!SDL_strcasecmp(v, "flute") || !SDL_strcasecmp(v, "fluit")) return ADL_FLUTE;
    if (!SDL_strcasecmp(v, "organ") || !SDL_strcasecmp(v, "orgel")) return ADL_ORGAN;
    if (!SDL_strcasecmp(v, "marimba") || !SDL_strcasecmp(v, "houten-klok") || !SDL_strcasecmp(v, "woodblock")) return ADL_MARIMBA;
    return ADL_CLARINET;
}

static void config_write(const char *path, const Config *c) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    char area_list[256] = "";
    for (int i = 0; i < 16; i++) { strcat(area_list, area_names[c->area_of_path[i]]); if (i < 15) strcat(area_list, ","); }
    char wp_str[16]; if (c->white_point > 0) snprintf(wp_str, sizeof wp_str, "%d", c->white_point); else snprintf(wp_str, sizeof wp_str, "auto");
    fprintf(f,
        "; " APP_NAME " v" APP_VERSION " settings\n"
        "; Lines starting with ; are comments.\n\n"
        "[game]\n"
        "; Folder with the original Blade Warrior files (BLADE.EXE, EGA, CGA, ...).\n"
        "; Empty = the folder this program is in.\n"
        "gamedir=%s\n"
        "; Speed of the game, in frames per second. Blade Warrior moves everything a\n"
        "; fixed step per frame, and with Speed = Fast in its Options menu it shows\n"
        "; one frame per refresh of the monitor (Medium: every second refresh, Slow:\n"
        "; every third). Blade Warrior Enhanced gives the emulated monitor this\n"
        "; refresh rate and runs the PC fast enough for every frame, so the game\n"
        "; runs at a steady speed without the slowdowns of a slow PC.\n"
        ";   20  about the average speed of a turbo XT (750 cycles in DOSBox)\n"
        ";   25  about the average speed of a 286 (1200 cycles), close to the Amiga\n"
        ";   27  the default: a little livelier\n"
        ";   70  the speed on a fast PC with a VGA card (70 Hz)\n"
        ";   0   as the original: a 70 Hz monitor and a PC as fast as 'cycles', so\n"
        ";       the speed depends on how busy the screen is\n"
        "; Ctrl+F11 / Ctrl+F12 make it slower / faster while playing (saved here).\n"
        "frame_rate=%g\n"
        "; Fit the frame rate to the monitor, so that every frame stays on the\n"
        "; screen equally long and the scrolling runs evenly: the nearest rate that\n"
        "; divides the refresh rate (144 Hz: 28.8 fps, 60 or 120 Hz: 30, 165 Hz:\n"
        "; 27.5). on or off (off: exactly frame_rate, shown 5 or 6 times in turn)\n"
        "frame_pacing=%s\n"
        "; Speed of the emulated PC, in the same unit as the 'cycles' setting of\n"
        "; DOSBox: about the number of instructions per millisecond. With a frame\n"
        "; rate set, this only needs to be high enough for every frame (the default\n"
        "; 40000 is plenty; the emulator sleeps while the game waits for the next\n"
        "; frame). With frame_rate=0 it sets the speed of the game: 750 is about a\n"
        "; turbo XT, 1200 a 286; Ctrl+F11 / Ctrl+F12 then change it.\n"
        "cycles=%g\n"
        "; Speed of the start-up - the adapter menu, the Image Works logo and the\n"
        "; title screen - until the main menu appears, in cycles as above. The\n"
        "; title screen stays while the game prepares the menu, so it lasts as long\n"
        "; as on a PC of this speed: 1200 as in DOSBox at 1200 cycles (about 20 s),\n"
        "; 750 a turbo XT. 0 = full speed. Esc (or Start on the gamepad) during\n"
        "; the start-up switches to full speed.\n"
        "intro_cycles=%g\n"
        "; Video adapter: vga, ega or cga starts the game with that adapter (the\n"
        "; game itself accepts it on its command line); menu shows the game's own\n"
        "; adapter menu at every start.\n"
        "adapter=%s\n\n",
        c->gamedir, c->frame_rate, c->frame_pacing ? "on" : "off", c->cycles, c->intro_cycles,
        c->adapter == 1 ? "cga" : c->adapter == 2 ? "ega" : c->adapter == 3 ? "vga" : "menu");
    fprintf(f,
        "[display]\n"
        "; 1 = start in full screen (Alt+Enter or F11 switches while playing)\n"
        "fullscreen=%d\n"
        "; window size at start\n"
        "width=%d\n"
        "height=%d\n"
        "; CRT shader of DOSBox Staging: crt-auto (choose by window size),\n"
        "; crt-1080p, crt-1440p, crt-4k or none. Ctrl+F6 switches it on and off.\n"
        "shader=%s\n"
        "; Monitor for the CRT shader:\n"
        ";   auto  VGA monitor when the game runs with VGA (adapter=),\n"
        ";         otherwise an EGA/CGA monitor\n"
        ";   ega   one picture line per scanline, as on an EGA or CGA monitor\n"
        ";   vga   double scanned, as on a VGA monitor\n"
        "; Ctrl+F5 switches between ega and vga while playing.\n"
        "monitor=%s\n"
        "; Colour of white with the CRT shader, in kelvin: auto = as the monitor\n"
        "; (VGA 7800, EGA 9300: slightly blue, as on a monitor of 1991), or a\n"
        "; number such as 6500 for neutral colours (as without the shader).\n"
        "white_point=%s\n"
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
        "; Scaling without CRT shader: sharp, nearest or linear\n"
        "scale=%s\n"
        "; 1 = show the picture in 4:3 like a monitor of 1991, 0 = square pixels\n"
        "aspect=%d\n"
        "; 1 = only whole-number scaling (without CRT shader)\n"
        "integer=%d\n"
        "; opengl (needed for the CRT shader) or sdl\n"
        "renderer=%s\n\n",
        c->fullscreen, c->width, c->height, shader_to_str(c->shader), monitor_to_str(c->monitor), wp_str,
        c->lightning ? "on" : "off", c->ltn_lo, c->ltn_hi, c->ltn_murk ? "on" : "off", c->murk_storm ? "on" : "off",
        c->area_colours ? "on" : "off", area_list, c->amiga_sprites ? "on" : "off", c->journal_map ? "on" : "off",
        c->scale_mode == 0 ? "nearest" : (c->scale_mode == 1 ? "linear" : "sharp"),
        c->aspect, c->integer_only, c->renderer_sdl ? "sdl" : "opengl");
    fprintf(f,
        "[sound]\n"
        "; The sound effects of the game were made for the PC speaker.\n"
        ";   adlib      every tone is played on an AdLib card (FM synthesis) with a\n"
        ";              softer instrument; the game never had AdLib sound, this is a\n"
        ";              new interpretation of the same effects\n"
        ";   pcspeaker  the PC speaker, as in 1991\n"
        ";   off        no sound\n"
        "; Ctrl+F4 switches between adlib and pcspeaker while playing (saved here).\n"
        "; The game's own Options menu can also switch the sound off.\n"
        "sound=%s\n"
        "; Instrument for adlib: clarinet (hollow, woody), flute (soft, almost a\n"
        "; pure tone), organ (full and calm) or marimba (struck wood, dies away)\n"
        "instrument=%s\n"
        "; New sound effects for adlib, after the Amiga version: a swish for every\n"
        "; sword swing (silent in DOS) and struck-metal sounds when you hit an\n"
        "; enemy or an enemy hits you (instead of the short tunes), and the sound of a\n"
        "; bag when you pick something up. on or off\n"
        "effects=%s\n"
        "; Thunder after the lightning (lightning=on) for adlib: a far rumble, or a\n"
        "; crack and a heavy rumble right after the flash when Murk is near. on or off\n"
        "thunder=%s\n"
        "; Music at start-up and in the main menu: a title theme for the OPL3 (Sound\n"
        "; Blaster Pro 2 / 16). Also in the game's Options menu. on or off\n"
        "music=%s\n"
        "; volume 0 - 100\n"
        "volume=%d\n\n"
        "[controls]\n"
        "; 1 = the mouse moves the game's pointer (in the menus, the map, the\n"
        "; laboratory and when trading); the game draws its own pointer.\n"
        "mouse=%d\n"
        "; 1 = one mouse click (or gamepad click) does one thing, however long the\n"
        ";     button is held. The original acts on every frame in which the button\n"
        ";     is down, so one click could change an option several times.\n"
        "; 0 = as the original.\n"
        "click_once=%d\n\n",
        c->sound == 1 ? "adlib" : (c->sound == 2 ? "pcspeaker" : "off"), instrument_names[c->instrument], c->effects ? "on" : "off", c->thunder ? "on" : "off", c->music ? "on" : "off", c->volume, c->mouse, c->click_once);
    fprintf(f,
        "[gamepad]\n"
        "; The left stick works as the cursor keys: walk left and right, Up =\n"
        "; catch, Down = pick up; in menus it moves the pointer. The right stick\n"
        "; moves the mouse pointer.\n"
        "; Values: a key (A-Z, 0-9, F1-F10, UP, DOWN, LEFT, RIGHT, PGUP, PGDN,\n"
        "; HOME, END, ENTER, SPACE, ESC, TAB, BACKSPACE), optionally with CTRL+,\n"
        "; ALT+ or SHIFT+ in front; 'click' (left mouse button at the pointer),\n"
        "; 'rclick' (right mouse button), 'layer' (hold for the second layer of\n"
        "; buttons, see [gamepad_layer]) or 'none'.\n"
        "; The attacks of the manual: CTRL+UP overhead slash, CTRL+LEFT low slash,\n"
        "; CTRL+RIGHT high thrust, CTRL+DOWN low thrust.\n");
    for (int i = 0; pad_order[i] >= 0; i++) fprintf(f, "%s=%s\n", pad_names[pad_order[i]], c->pad[pad_order[i]][0] ? c->pad[pad_order[i]] : "none");
    fprintf(f,
        "; dead zone of the sticks, 0.1 - 0.8\n"
        "deadzone=%g\n"
        "; speed of the mouse pointer on the right stick\n"
        "pointer_speed=%g\n\n"
        "[gamepad_layer]\n"
        "; Buttons while the 'layer' button (LB) is held. By default the ten spell\n"
        "; slots (F1 - F10) that you fill in the laboratory.\n", c->deadzone, c->pointer_speed);
    for (int i = 0; pad_order[i] >= 0; i++) {
        int b = pad_order[i];
        if (!strcmp(c->pad[b], "layer")) continue;
        fprintf(f, "%s=%s\n", pad_names[b], c->pad_lb[b][0] ? c->pad_lb[b] : "none");
    }
    fclose(f);
}

static void config_load(Config *cfg, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { config_write(path, cfg); return; }
    char line[512], section[32] = "";
    int old_ini = 0, first = 1;
    while (fgets(line, sizeof line, f)) {
        if (first) { old_ini = strstr(line, " v0.1.") != NULL; first = 0; }
        char *s = trim(line);
        if (!*s || *s == ';' || *s == '#') continue;
        if (*s == '[') { snprintf(section, sizeof section, "%s", s + 1); char *e = strchr(section, ']'); if (e) *e = 0; continue; }
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        for (char *p = k; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (!strcmp(section, "game")) {
            if (!strcmp(k, "gamedir")) snprintf(cfg->gamedir, sizeof cfg->gamedir, "%s", v);
            else if (!strcmp(k, "cycles") && !old_ini) cfg->cycles = atof(v); /* 0.1.x: cycles set the game speed */
            else if (!strcmp(k, "frame_rate")) cfg->frame_rate = atof(v);
            else if (!strcmp(k, "frame_pacing")) cfg->frame_pacing = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "intro_cycles")) cfg->intro_cycles = atof(v);
            else if (!strcmp(k, "adapter")) cfg->adapter = !SDL_strcasecmp(v, "cga") ? 1 : !SDL_strcasecmp(v, "ega") ? 2 : !SDL_strcasecmp(v, "vga") ? 3 : 0;
        } else if (!strcmp(section, "display")) {
            if (!strcmp(k, "fullscreen")) cfg->fullscreen = atoi(v);
            else if (!strcmp(k, "width")) cfg->width = atoi(v);
            else if (!strcmp(k, "height")) cfg->height = atoi(v);
            else if (!strcmp(k, "scale")) cfg->scale_mode = !strcmp(v, "nearest") ? 0 : (!strcmp(v, "linear") ? 1 : 2);
            else if (!strcmp(k, "aspect")) cfg->aspect = atoi(v);
            else if (!strcmp(k, "integer")) cfg->integer_only = atoi(v);
            else if (!strcmp(k, "shader")) cfg->shader = shader_from_str(v);
            else if (!strcmp(k, "white_point")) cfg->white_point = SDL_strcasecmp(v, "auto") ? SDL_clamp(atoi(v), 0, 20000) : 0;
            else if (!strcmp(k, "monitor")) cfg->monitor = !SDL_strcasecmp(v, "ega") ? MON_EGA : (!SDL_strcasecmp(v, "vga") ? MON_VGA : MON_AUTO);
            else if (!strcmp(k, "renderer")) cfg->renderer_sdl = !SDL_strcasecmp(v, "sdl");
            else if (!strcmp(k, "lightning")) {
                cfg->lightning = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
                if (!SDL_strcasecmp(v, "storm")) { cfg->ltn_lo = 2; cfg->ltn_hi = 10; }   /* 0.4.0 */
                if (!SDL_strcasecmp(v, "rare")) { cfg->ltn_lo = 6; cfg->ltn_hi = 20; }
            }
            else if (!strcmp(k, "lightning_pause")) {
                double a = 0, b = 0; int n = sscanf(v, "%lf-%lf", &a, &b);
                if (n == 1) b = a;
                if (n >= 1) { if (a < 0.5) a = 0.5; if (b < a) b = a; if (b > 600) b = 600; cfg->ltn_lo = a; cfg->ltn_hi = b; }
            }
            else if (!strcmp(k, "journal_map")) cfg->journal_map = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "amiga_sprites")) cfg->amiga_sprites = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "area_colours") || !strcmp(k, "area_colors")) cfg->area_colours = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "area_palettes")) {
                char buf[512]; snprintf(buf, sizeof buf, "%s", v);
                int i = 0;
                for (char *tok = strtok(buf, ", "); tok && i < 16; tok = strtok(NULL, ", "), i++) { int a = area_from_str(tok); if (a >= 0) cfg->area_of_path[i] = a; }
            }
            else if (!strcmp(k, "murk_storm")) cfg->murk_storm = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "lightning_murk")) cfg->ltn_murk = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
        } else if (!strcmp(section, "sound")) {
            if (!strcmp(k, "sound")) cfg->sound = !SDL_strcasecmp(v, "pcspeaker") || !SDL_strcasecmp(v, "speaker") ? 2
                                                 : (!SDL_strcasecmp(v, "off") || !strcmp(v, "0") ? 0 : 1);
            else if (!strcmp(k, "instrument")) cfg->instrument = instrument_from_str(v);
            else if (!strcmp(k, "effects")) cfg->effects = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "thunder")) cfg->thunder = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "music")) cfg->music = !(!SDL_strcasecmp(v, "off") || !strcmp(v, "0"));
            else if (!strcmp(k, "volume")) cfg->volume = atoi(v);
        } else if (!strcmp(section, "controls")) {
            if (!strcmp(k, "mouse")) cfg->mouse = atoi(v);
            else if (!strcmp(k, "click_once")) cfg->click_once = atoi(v);
        } else if (!strcmp(section, "gamepad") || !strcmp(section, "gamepad_layer")) {
            int layer = !strcmp(section, "gamepad_layer");
            if (!layer && !strcmp(k, "deadzone")) cfg->deadzone = (float)atof(v);
            else if (!layer && !strcmp(k, "pointer_speed")) cfg->pointer_speed = (float)atof(v);
            else for (int i = 0; i < PB_COUNT; i++)
                if (!strcmp(k, pad_names[i])) snprintf(layer ? cfg->pad_lb[i] : cfg->pad[i], 32, "%s", v);
        }
    }
    fclose(f);
    if (cfg->cycles < 100) cfg->cycles = 100;
    if (cfg->cycles > 100000) cfg->cycles = 100000;
    if (cfg->frame_rate < 0) cfg->frame_rate = 0;
    if (cfg->frame_rate > 0 && cfg->frame_rate < 10) cfg->frame_rate = 10;
    if (cfg->frame_rate > 70) cfg->frame_rate = 70;
    if (cfg->intro_cycles < 0) cfg->intro_cycles = 0;
    if (cfg->intro_cycles > 0 && cfg->intro_cycles < 100) cfg->intro_cycles = 100;
    if (cfg->deadzone < 0.1f) cfg->deadzone = 0.1f;
    if (cfg->deadzone > 0.8f) cfg->deadzone = 0.8f;
}

/* change one key in the ini file, keeping everything else */
static void ini_set(const char *path, const char *section, const char *key, const char *value) {
    FILE *f = fopen(path, "r");
    static char buf[65536]; size_t n = 0;
    if (f) { n = fread(buf, 1, sizeof buf - 1, f); fclose(f); }
    buf[n] = 0;
    static char out[70000]; size_t o = 0;
    char cur[64] = ""; int done = 0, in_sec = 0;
    char *line = buf;
    while (*line) {
        char *nl = strchr(line, '\n');
        size_t len = nl ? (size_t)(nl - line + 1) : strlen(line);
        char tmp[512]; size_t tl = len < sizeof tmp - 1 ? len : sizeof tmp - 1;
        memcpy(tmp, line, tl); tmp[tl] = 0;
        char *t = trim(tmp);
        if (*t == '[') {
            if (in_sec && !done) { o += (size_t)snprintf(out + o, sizeof out - o, "%s=%s\n", key, value); done = 1; }
            snprintf(cur, sizeof cur, "%s", t + 1); char *e = strchr(cur, ']'); if (e) *e = 0;
            in_sec = !SDL_strcasecmp(cur, section);
        } else if (in_sec && !done) {
            char *eq = strchr(t, '=');
            if (eq && *t != ';') {
                *eq = 0;
                if (!SDL_strcasecmp(trim(t), key)) {
                    o += (size_t)snprintf(out + o, sizeof out - o, "%s=%s\n", key, value); done = 1;
                    line += len; continue;
                }
            }
        }
        if (o + len < sizeof out) { memcpy(out + o, line, len); o += len; }
        line += len;
    }
    if (!done) {
        if (!in_sec) o += (size_t)snprintf(out + o, sizeof out - o, "%s[%s]\n", (o && out[o - 1] != '\n') ? "\n" : "", section);
        o += (size_t)snprintf(out + o, sizeof out - o, "%s=%s\n", key, value);
    }
    f = fopen(path, "w");
    if (f) { fwrite(out, 1, o, f); fclose(f); }
}

static int ini_get(const char *path, const char *section, const char *key, char *out, size_t outsz) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512], cur[64] = ""; int found = 0;
    while (!found && fgets(line, sizeof line, f)) {
        char *t = trim(line);
        if (*t == '[') { snprintf(cur, sizeof cur, "%s", t + 1); char *e = strchr(cur, ']'); if (e) *e = 0; continue; }
        char *eq = strchr(t, '=');
        if (!eq || *t == ';' || SDL_strcasecmp(cur, section)) continue;
        *eq = 0;
        if (!SDL_strcasecmp(trim(t), key)) { snprintf(out, outsz, "%s", trim(eq + 1)); found = 1; }
    }
    fclose(f);
    return found;
}
/* the [mapped] section (places visited per save game) of an older ini file,
 * added to the rewritten one */
static void ini_copy_section(const char *from, const char *to, const char *section) {
    FILE *f = fopen(from, "r"), *g;
    if (!f) return;
    g = fopen(to, "a");
    if (!g) { fclose(f); return; }
    char line[512], cur[64] = ""; int any = 0;
    while (fgets(line, sizeof line, f)) {
        char tmp[512]; snprintf(tmp, sizeof tmp, "%s", line);
        char *t = trim(tmp);
        if (*t == '[') { snprintf(cur, sizeof cur, "%s", t + 1); char *e = strchr(cur, ']'); if (e) *e = 0; if (!SDL_strcasecmp(cur, section) && !any) { fprintf(g, "\n[%s]\n", section); any = 1; } continue; }
        if (!SDL_strcasecmp(cur, section) && *t && *t != ';') fputs(line, g);
    }
    fclose(f); fclose(g);
}

/* ------------------------------------------------------------------ keys */
/* SDL scancode -> XT set 1 (bit 8 = E0 extended) */
static int sdl_to_xt(SDL_Scancode sc) {
    switch (sc) {
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_1: return 0x02; case SDL_SCANCODE_2: return 0x03; case SDL_SCANCODE_3: return 0x04;
    case SDL_SCANCODE_4: return 0x05; case SDL_SCANCODE_5: return 0x06; case SDL_SCANCODE_6: return 0x07;
    case SDL_SCANCODE_7: return 0x08; case SDL_SCANCODE_8: return 0x09; case SDL_SCANCODE_9: return 0x0A;
    case SDL_SCANCODE_0: return 0x0B; case SDL_SCANCODE_MINUS: return 0x0C; case SDL_SCANCODE_EQUALS: return 0x0D;
    case SDL_SCANCODE_BACKSPACE: return 0x0E; case SDL_SCANCODE_TAB: return 0x0F;
    case SDL_SCANCODE_Q: return 0x10; case SDL_SCANCODE_W: return 0x11; case SDL_SCANCODE_E: return 0x12;
    case SDL_SCANCODE_R: return 0x13; case SDL_SCANCODE_T: return 0x14; case SDL_SCANCODE_Y: return 0x15;
    case SDL_SCANCODE_U: return 0x16; case SDL_SCANCODE_I: return 0x17; case SDL_SCANCODE_O: return 0x18;
    case SDL_SCANCODE_P: return 0x19; case SDL_SCANCODE_LEFTBRACKET: return 0x1A; case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
    case SDL_SCANCODE_RETURN: return 0x1C; case SDL_SCANCODE_LCTRL: return 0x1D;
    case SDL_SCANCODE_A: return 0x1E; case SDL_SCANCODE_S: return 0x1F; case SDL_SCANCODE_D: return 0x20;
    case SDL_SCANCODE_F: return 0x21; case SDL_SCANCODE_G: return 0x22; case SDL_SCANCODE_H: return 0x23;
    case SDL_SCANCODE_J: return 0x24; case SDL_SCANCODE_K: return 0x25; case SDL_SCANCODE_L: return 0x26;
    case SDL_SCANCODE_SEMICOLON: return 0x27; case SDL_SCANCODE_APOSTROPHE: return 0x28; case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_LSHIFT: return 0x2A; case SDL_SCANCODE_BACKSLASH: return 0x2B;
    case SDL_SCANCODE_Z: return 0x2C; case SDL_SCANCODE_X: return 0x2D; case SDL_SCANCODE_C: return 0x2E;
    case SDL_SCANCODE_V: return 0x2F; case SDL_SCANCODE_B: return 0x30; case SDL_SCANCODE_N: return 0x31;
    case SDL_SCANCODE_M: return 0x32; case SDL_SCANCODE_COMMA: return 0x33; case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: return 0x35; case SDL_SCANCODE_RSHIFT: return 0x36; case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_LALT: return 0x38; case SDL_SCANCODE_SPACE: return 0x39; case SDL_SCANCODE_CAPSLOCK: return 0x3A;
    case SDL_SCANCODE_F1: return 0x3B; case SDL_SCANCODE_F2: return 0x3C; case SDL_SCANCODE_F3: return 0x3D;
    case SDL_SCANCODE_F4: return 0x3E; case SDL_SCANCODE_F5: return 0x3F; case SDL_SCANCODE_F6: return 0x40;
    case SDL_SCANCODE_F7: return 0x41; case SDL_SCANCODE_F8: return 0x42; case SDL_SCANCODE_F9: return 0x43;
    case SDL_SCANCODE_F10: return 0x44; case SDL_SCANCODE_NUMLOCKCLEAR: return 0x45; case SDL_SCANCODE_SCROLLLOCK: return 0x46;
    case SDL_SCANCODE_KP_7: return 0x47; case SDL_SCANCODE_KP_8: return 0x48; case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_KP_MINUS: return 0x4A; case SDL_SCANCODE_KP_4: return 0x4B; case SDL_SCANCODE_KP_5: return 0x4C;
    case SDL_SCANCODE_KP_6: return 0x4D; case SDL_SCANCODE_KP_PLUS: return 0x4E; case SDL_SCANCODE_KP_1: return 0x4F;
    case SDL_SCANCODE_KP_2: return 0x50; case SDL_SCANCODE_KP_3: return 0x51; case SDL_SCANCODE_KP_0: return 0x52;
    case SDL_SCANCODE_KP_PERIOD: return 0x53;
    case SDL_SCANCODE_KP_ENTER: return 0x11C; case SDL_SCANCODE_RCTRL: return 0x11D; case SDL_SCANCODE_KP_DIVIDE: return 0x135;
    case SDL_SCANCODE_RALT: return 0x138; case SDL_SCANCODE_HOME: return 0x147; case SDL_SCANCODE_UP: return 0x148;
    case SDL_SCANCODE_PAGEUP: return 0x149; case SDL_SCANCODE_LEFT: return 0x14B; case SDL_SCANCODE_RIGHT: return 0x14D;
    case SDL_SCANCODE_END: return 0x14F; case SDL_SCANCODE_DOWN: return 0x150; case SDL_SCANCODE_PAGEDOWN: return 0x151;
    case SDL_SCANCODE_INSERT: return 0x152; case SDL_SCANCODE_DELETE: return 0x153;
    default: return 0;
    }
}

enum { ACT_NONE = 0, ACT_KEY, ACT_CLICK, ACT_RCLICK, ACT_LAYER };
typedef struct { int type; int mods; int key; } Action;

static int key_by_name(const char *n) {
    static const struct { const char *name; int code; } t[] = {
        {"ESC", 0x01}, {"ENTER", 0x1C}, {"RETURN", 0x1C}, {"SPACE", 0x39}, {"TAB", 0x0F}, {"BACKSPACE", 0x0E},
        {"UP", 0x148}, {"DOWN", 0x150}, {"LEFT", 0x14B}, {"RIGHT", 0x14D},
        {"PGUP", 0x149}, {"PGDN", 0x151}, {"PAGEUP", 0x149}, {"PAGEDOWN", 0x151}, {"HOME", 0x147}, {"END", 0x14F},
        {"INSERT", 0x152}, {"DELETE", 0x153},
        {"F1", 0x3B}, {"F2", 0x3C}, {"F3", 0x3D}, {"F4", 0x3E}, {"F5", 0x3F}, {"F6", 0x40}, {"F7", 0x41},
        {"F8", 0x42}, {"F9", 0x43}, {"F10", 0x44}, {NULL, 0}};
    for (int i = 0; t[i].name; i++) if (!SDL_strcasecmp(t[i].name, n)) return t[i].code;
    if (strlen(n) == 1) {
        static const char *row = "\x1b" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./";
        char ch = (char)tolower((unsigned char)n[0]);
        for (int i = 0; i < 0x35; i++) if (row[i] == ch && ch) return i + 1;
    }
    return 0;
}

static Action parse_action(const char *s) {
    Action a; memset(&a, 0, sizeof a);
    if (!s[0] || !SDL_strcasecmp(s, "none")) return a;
    if (!SDL_strcasecmp(s, "click")) { a.type = ACT_CLICK; return a; }
    if (!SDL_strcasecmp(s, "rclick")) { a.type = ACT_RCLICK; return a; }
    if (!SDL_strcasecmp(s, "layer")) { a.type = ACT_LAYER; return a; }
    const char *p = s;
    for (;;) {
        if (!SDL_strncasecmp(p, "ALT+", 4)) { a.mods |= 1; p += 4; }
        else if (!SDL_strncasecmp(p, "CTRL+", 5)) { a.mods |= 2; p += 5; }
        else if (!SDL_strncasecmp(p, "SHIFT+", 6)) { a.mods |= 4; p += 6; }
        else break;
    }
    a.key = key_by_name(p);
    if (a.key) a.type = ACT_KEY;
    return a;
}

/* ------------------------------------------------------------------ app */
typedef struct {
    Config cfg;
    Machine *m;
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex, *sharp;
    int tex_w, tex_h, sharp_k;
    SDL_AudioStream *audio;
    SDL_AudioStream *mus_audio;   /* the title theme, filled from the audio thread */
    MusicPlayer *music;
    SDL_Gamepad *pad;
    Action act[PB_COUNT], act_lb[PB_COUNT];
    int btn_down[PB_COUNT];       /* button state (incl. triggers) */
    Action btn_held[PB_COUNT];    /* action started by the button, released with it */
    int layer_held;
    int stick_keys[4];            /* arrow keys held by the left stick: L R U D */
    int attack_active;            /* a CTRL+arrow attack is held: stick arrows paused */
    SDL_FRect dst;
    uint32_t *frame;
    char base[1024];
    char status[128];
    Uint64 status_until;
    float ptr_fx, ptr_fy;
    double tempo, tempo_emu0;
    Uint64 tempo_t0;
    CrtGL *gl;
    const char *shader_name;
    int monitor_ega;              /* monitor in use (resolved from auto) */
    char ini_path[1200], log_path[1200];
    char gl_error[512];
    int mouse_btn_pad;            /* mouse buttons held by gamepad */
    int mouse_btn_host;           /* mouse buttons held by the real mouse */
    int mouse_btn_key;            /* click made for M / I (back from map or inventory) */
    int btn_esc;                  /* B held as Esc */
    Uint64 key_click_end; int key_click_x, key_click_y;
    SDL_Scancode pending_sc; Uint64 pending_until, pending_release; /* I / M / J pressed on the map or inventory */
    int show_position;            /* Ctrl+F3: path, place and palette in the title bar */
    /* frame pacing: the emulation advances one monitor frame per loop */
    double refresh;          /* monitor refresh rate (Hz), 0 unknown */
    int pace_n;              /* monitor frames per game frame, 0 = no pacing */
    double pace_wall, pace_emu, pace_avg; Uint64 refresh_check;
} App;

/* SDL's audio thread asks for more music: make exactly that much */
static void SDLCALL music_feed(void *ud, SDL_AudioStream *st, int additional, int total) {
    (void)total;
    int16_t buf[1024 * 2];
    int frames = (additional + 3) / 4;
    while (frames > 0) {
        int n = frames < 1024 ? frames : 1024;
        music_render((MusicPlayer *)ud, buf, n);
        SDL_PutAudioStreamData(st, buf, n * 4);
        frames -= n;
    }
}

static void send_key(App *a, int code, int down) {
    if (!code) return;
    machine_key(a->m, code & 0xFF, (code & 0x100) != 0, down);
}
static void send_mods(App *a, int mods, int down) {
    if (mods & 2) send_key(a, 0x1D, down);
    if (mods & 1) send_key(a, 0x38, down);
    if (mods & 4) send_key(a, 0x2A, down);
}

static void update_mouse_buttons(App *a) {
    machine_mouse_buttons(a->m, a->mouse_btn_pad | a->mouse_btn_host | a->mouse_btn_key);
}

/* M or Esc on the map and I or Esc on the inventory go back to the world,
 * as a mouse click does: a click in the bottom left corner, where nothing is
 * chosen; the pointer goes back to where it was. The key itself does not
 * reach the game (an Esc would open the main menu once back in the world).
 * I or J on the map and M or J on the inventory go back the same way and
 * then open that screen (the inventory, the map or the journal). */
static int key_back_click(App *a, SDL_Scancode sc) {
    int scr = machine_screen(a->m);
    int back = (scr == SCREEN_MAP && (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_ESCAPE)) ||
               (scr == SCREEN_INVENTORY && (sc == SDL_SCANCODE_I || sc == SDL_SCANCODE_ESCAPE));
    int go = (scr == SCREEN_MAP && (sc == SDL_SCANCODE_I || sc == SDL_SCANCODE_J)) ||
             (scr == SCREEN_INVENTORY && (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_J));
    if (!back && !go) return 0;
    if (a->mouse_btn_key) return 1;
    a->key_click_x = a->m->mouse_x; a->key_click_y = a->m->mouse_y;
    machine_mouse_abs(a->m, 0.005, 0.995);
    a->mouse_btn_key = 1; update_mouse_buttons(a);
    a->key_click_end = SDL_GetTicks() + 150;
    if (go) { a->pending_sc = sc; a->pending_until = SDL_GetTicks() + 3000; }
    return 1;
}
static void key_back_click_update(App *a) {
    Uint64 now = SDL_GetTicks();
    if (a->pending_release && now >= a->pending_release) {
        send_key(a, sdl_to_xt(a->pending_sc), 0);
        a->pending_release = 0; a->pending_sc = SDL_SCANCODE_UNKNOWN;
    }
    if (a->mouse_btn_key && now >= a->key_click_end) {
        a->mouse_btn_key = 0; update_mouse_buttons(a);
        a->m->mouse_x = a->key_click_x; a->m->mouse_y = a->key_click_y;
    }
    /* the next screen, once the world is back */
    if (a->pending_sc && !a->pending_release && !a->mouse_btn_key) {
        if (now > a->pending_until) { a->pending_sc = SDL_SCANCODE_UNKNOWN; return; }
        if (machine_screen(a->m) != SCREEN_OTHER || !a->m->sky_visible) return;
        if (a->pending_sc == SDL_SCANCODE_J) {
            if (machine_journal_open(a->m)) a->pending_sc = SDL_SCANCODE_UNKNOWN;
        } else {
            send_key(a, sdl_to_xt(a->pending_sc), 1);   /* held for 100 ms, as a key press */
            a->pending_release = now + 100;
        }
    }
}

static const int arrow_codes[4] = {0x14B, 0x14D, 0x148, 0x150}; /* L R U D */

/* Release or restore the arrow keys the left stick is holding. While an
 * attack (CTRL + arrow) is held, the stick's own arrows are released, so the
 * game sees exactly the combination of the manual. */
static void stick_pause(App *a, int pause) {
    for (int i = 0; i < 4; i++) if (a->stick_keys[i]) send_key(a, arrow_codes[i], !pause);
}

static void action_down(App *a, Action *act) {
    switch (act->type) {
    case ACT_KEY:
        if ((act->mods & 2) && (act->key == 0x148 || act->key == 0x150 || act->key == 0x14B || act->key == 0x14D)) {
            if (!a->attack_active++) stick_pause(a, 1);
        }
        send_mods(a, act->mods, 1);
        send_key(a, act->key, 1);
        break;
    case ACT_CLICK: a->mouse_btn_pad |= 1; update_mouse_buttons(a); break;
    case ACT_RCLICK: a->mouse_btn_pad |= 2; update_mouse_buttons(a); break;
    default: break;
    }
}
static void action_up(App *a, Action *act) {
    switch (act->type) {
    case ACT_KEY:
        send_key(a, act->key, 0);
        send_mods(a, act->mods, 0);
        if ((act->mods & 2) && (act->key == 0x148 || act->key == 0x150 || act->key == 0x14B || act->key == 0x14D)) {
            if (a->attack_active > 0 && !--a->attack_active) stick_pause(a, 0);
        }
        break;
    case ACT_CLICK: a->mouse_btn_pad &= ~1; update_mouse_buttons(a); break;
    case ACT_RCLICK: a->mouse_btn_pad &= ~2; update_mouse_buttons(a); break;
    default: break;
    }
}

static void pad_button(App *a, int b, int down) {
    if (b < 0 || b >= PB_COUNT || a->btn_down[b] == down) return;
    a->btn_down[b] = down;
    /* the journal: d-pad left/right pages, up/down switches between scrolls
     * and hints, B or Back closes it */
    if (machine_journal_active(a->m) && down) {
        switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: machine_journal_key(a->m, JOURNAL_LEFT); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: machine_journal_key(a->m, JOURNAL_RIGHT); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: machine_journal_key(a->m, JOURNAL_TAB); break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: machine_journal_key(a->m, JOURNAL_TAB_BACK); break;
        case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: case SDL_GAMEPAD_BUTTON_START: machine_journal_close(a->m); break;
        default: break;
        }
        return;
    }
    /* B on the menus, map, inventory, laboratory and trade screen is Esc */
    if (b == SDL_GAMEPAD_BUTTON_EAST && !a->layer_held && (down ? machine_menu_screen(a->m) : a->btn_esc)) {
        if (down) {
            if (key_back_click(a, SDL_SCANCODE_ESCAPE)) return;
            a->btn_esc = 1; send_key(a, 0x01, 1);
        } else { a->btn_esc = 0; send_key(a, 0x01, 0); }
        return;
    }
    if (down) {
        Action *act = &a->act[b];
        if (act->type == ACT_LAYER) { a->layer_held = 1; a->btn_held[b] = *act; return; }
        if (a->layer_held && a->act_lb[b].type != ACT_NONE) act = &a->act_lb[b];
        a->btn_held[b] = *act;
        action_down(a, act);
    } else {
        Action act = a->btn_held[b];
        memset(&a->btn_held[b], 0, sizeof act);
        if (act.type == ACT_LAYER) { a->layer_held = 0; return; }
        action_up(a, &act);
    }
}

static void update_layout(App *a) {
    if (a->gl) return; /* computed for every frame in crtgl_frame */
    int ww, wh;
    SDL_GetRenderOutputSize(a->ren, &ww, &wh);
    double src_w = 320, src_h = a->cfg.aspect ? 240 : 200;
    double s = SDL_min(ww / src_w, wh / src_h);
    if (a->cfg.integer_only && s >= 1) s = SDL_floor(s);
    a->dst.w = (float)(src_w * s); a->dst.h = (float)(src_h * s);
    a->dst.x = (float)((ww - a->dst.w) / 2); a->dst.y = (float)((wh - a->dst.h) / 2);
}

/* the game's frame rate as used: frame_rate, or with frame_pacing the
 * nearest rate that divides the monitor's refresh rate */
static double game_rate(App *a) {
    if (a->cfg.frame_rate <= 0) return 0;
    return a->pace_n ? a->refresh / a->pace_n : a->cfg.frame_rate;
}
static void apply_rate(App *a) {
    a->pace_n = 0;
    if (a->cfg.frame_pacing && a->cfg.frame_rate > 0 && a->refresh >= 30 && a->pace_avg > 0.7 / a->refresh) {
        int n = (int)(a->refresh / a->cfg.frame_rate + 0.5);
        a->pace_n = n < 1 ? 1 : n;
    }
    double f = game_rate(a);
    if (a->m->intro_phase == 1) a->m->saved_retrace_hz = f; else a->m->retrace_hz = f;
}
static void update_title(App *a);
static void check_refresh(App *a) {
    SDL_DisplayID d = SDL_GetDisplayForWindow(a->win);
    const SDL_DisplayMode *dm = d ? SDL_GetCurrentDisplayMode(d) : NULL;
    double r = dm ? dm->refresh_rate : 0;
    int was = a->pace_n; double wr = a->refresh;
    a->refresh = r;
    apply_rate(a);
    if (was != a->pace_n || wr != r) update_title(a);
}

static void update_title(App *a) {
    char title[256];
    double gr = game_rate(a);
    int n = a->cfg.frame_rate > 0 ? snprintf(title, sizeof title, gr == (int)gr ? APP_NAME " v" APP_VERSION "  |  %.0f fps" : APP_NAME " v" APP_VERSION "  |  %.1f fps", gr)
                                  : snprintf(title, sizeof title, APP_NAME " v" APP_VERSION "  |  %.0f cycles", a->cfg.cycles);
    if (a->tempo > 0 && a->tempo < 0.97) n += snprintf(title + n, sizeof title - n, "  |  tempo %.0f%%", a->tempo * 100);
    int pp, pl, mp, ml, md;
    if (a->show_position && a->m && machine_position(a->m, &pp, &pl, &mp, &ml, &md)) {
        n += snprintf(title + n, sizeof title - n, "  |  path %d, place %d  |  Murk: path %d, place %d", pp, pl, mp, ml);
        if (md >= 0 && md < 99) n += snprintf(title + n, sizeof title - n, ", %d steps away", md);
    }
    if (a->status[0]) snprintf(title + n, sizeof title - n, "  |  %s", a->status);
    SDL_SetWindowTitle(a->win, title);
}

static void set_status(App *a, const char *msg) {
    snprintf(a->status, sizeof a->status, "%s", msg);
    a->status_until = SDL_GetTicks() + 2500;
    update_title(a);
}

static void gl_text_box(App *a, int x, int y, const char *txt, uint32_t col) {
    static uint32_t buf[(160 * 8 + 8) * 14];
    int n = (int)strlen(txt);
    if (n > 160) n = 160;
    int bw = n * 8 + 8, bh = 14;
    const uint8_t *font = machine_font8x8();
    for (int i = 0; i < bw * bh; i++) buf[i] = 0xC8000000u;
    for (int c = 0; c < n; c++)
        for (int yy = 0; yy < 8; yy++)
            for (int xx = 0; xx < 8; xx++)
                if (font[(uint8_t)txt[c] * 8 + yy] & (0x80 >> xx)) buf[(3 + yy) * bw + 4 + c * 8 + xx] = col;
    crtgl_overlay(a->gl, buf, bw, bh, x * 2, y * 2, 2);
}

/* the monitor follows the game: with 'auto' a VGA monitor once the game has
 * programmed the VGA colour registers (it does so only after you choose VGA) */
static void resolve_monitor(App *a) {
    int ega;
    if (a->cfg.monitor == MON_EGA) ega = 1;
    else if (a->cfg.monitor == MON_VGA) ega = 0;
    else ega = a->m->stat_dac == 0;
    if (a->gl && ega != a->monitor_ega) { crtgl_set_monitor(a->gl, ega); a->shader_name = NULL; }
    a->monitor_ega = ega;
}

static void present_gl(App *a, int w, int h) {
    const char *nm = crtgl_frame(a->gl, a->frame, w, h, a->cfg.shader, a->cfg.scale_mode,
                                 a->cfg.aspect, a->cfg.integer_only, &a->dst);
    if (nm[0] && nm != a->shader_name) {
        if (a->shader_name && a->cfg.shader != SHADER_NONE) {
            char msg[96]; snprintf(msg, sizeof msg, "Display: %s", nm);
            set_status(a, msg);
        }
        a->shader_name = nm;
    }
    if (a->status[0] && SDL_GetTicks() < a->status_until) gl_text_box(a, 4, 4, a->status, 0xFF78E6FFu);
    else if (a->status[0]) { a->status[0] = 0; update_title(a); }
    const char *gs = getenv("BWE_DEBUG_GLSHOT");
    if (gs && (a->m->time_us >= atof(gs) * 1e6 || (getenv("BWE_DEBUG_JOURNAL") && machine_journal_active(a->m)))) {
        static int done;
        if (!done) {
            int ww, wh; crtgl_output_size(a->gl, &ww, &wh);
            uint8_t *px = malloc((size_t)ww * wh * 4);
            crtgl_read(a->gl, px, ww, wh);
            char fn[1200]; snprintf(fn, sizeof fn, "%sglshot.ppm", a->base);
            FILE *f = fopen(fn, "wb");
            if (f) { fprintf(f, "P6 %d %d 255\n", ww, wh); for (int i = 0; i < ww * wh; i++) fwrite(px + i * 4, 1, 3, f); fclose(f); }
            free(px);
            done = 1;
            if (getenv("BWE_DEBUG_QUIT")) { fprintf(stderr, "[title] %s\n", SDL_GetWindowTitle(a->win)); a->m->exited = 1; }
        }
    }
    crtgl_swap(a->gl);
}

static void present(App *a) {
    int w, h;
    if (!machine_render(a->m, a->frame, &w, &h)) return;
    resolve_monitor(a);
    if (a->gl) { present_gl(a, w, h); return; }
    if (!a->tex || w != a->tex_w || h != a->tex_h) {
        if (a->tex) SDL_DestroyTexture(a->tex);
        if (a->sharp) { SDL_DestroyTexture(a->sharp); a->sharp = NULL; }
        a->tex = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        SDL_SetTextureScaleMode(a->tex, a->cfg.scale_mode == 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        a->tex_w = w; a->tex_h = h;
        update_layout(a);
    }
    SDL_UpdateTexture(a->tex, NULL, a->frame, w * 4);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    SDL_RenderClear(a->ren);
    if (a->cfg.scale_mode == 2) {
        int k = (int)SDL_ceil(SDL_max(a->dst.w / w, a->dst.h / h));
        if (k < 1) k = 1;
        if (k > 8) k = 8;
        if (!a->sharp || a->sharp_k != k) {
            if (a->sharp) SDL_DestroyTexture(a->sharp);
            a->sharp = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, w * k, h * k);
            SDL_SetTextureScaleMode(a->sharp, SDL_SCALEMODE_LINEAR);
            a->sharp_k = k;
        }
        SDL_SetRenderTarget(a->ren, a->sharp);
        SDL_RenderTexture(a->ren, a->tex, NULL, NULL);
        SDL_SetRenderTarget(a->ren, NULL);
        SDL_RenderTexture(a->ren, a->sharp, NULL, &a->dst);
    } else {
        SDL_RenderTexture(a->ren, a->tex, NULL, &a->dst);
    }
    if (a->status[0] && SDL_GetTicks() < a->status_until) {
        SDL_SetRenderScale(a->ren, 2, 2);
        SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 200);
        SDL_FRect r = {4, 4, (float)(strlen(a->status) * 8 + 8), 14};
        SDL_RenderFillRect(a->ren, &r);
        SDL_SetRenderDrawColor(a->ren, 255, 230, 120, 255);
        SDL_RenderDebugText(a->ren, 8, 7, a->status);
        SDL_SetRenderScale(a->ren, 1, 1);
    } else if (a->status[0]) {
        a->status[0] = 0;
        update_title(a);
    }
    SDL_RenderPresent(a->ren);
}

static void screenshot(App *a) {
    int w, h;
    machine_render(a->m, a->frame, &w, &h);
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ABGR8888, a->frame, w * 4);
    if (!s) return;
    char fn[1200];
    for (int i = 1; i < 10000; i++) {
        snprintf(fn, sizeof fn, "%sblade%04d.bmp", a->base, i);
        FILE *f = fopen(fn, "rb");
        if (f) { fclose(f); continue; }
        break;
    }
    SDL_SaveBMP(s, fn);
    SDL_DestroySurface(s);   /* no message: it would show on screenshots taken by Steam */
}

static void open_first_pad(App *a) {
    if (a->pad) return;
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    if (ids && n > 0) {
        a->pad = SDL_OpenGamepad(ids[0]);
        if (a->pad) {
            char msg[128];
            snprintf(msg, sizeof msg, "Gamepad: %s", SDL_GetGamepadName(a->pad));
            set_status(a, msg);
        }
    }
    SDL_free(ids);
}

static float axis(App *a, SDL_GamepadAxis ax, float dz) {
    float v = SDL_GetGamepadAxis(a->pad, ax) / 32767.0f;
    if (v > 1) v = 1; if (v < -1) v = -1;
    if (SDL_fabsf(v) < dz) return 0;
    return (v > 0 ? 1 : -1) * (SDL_fabsf(v) - dz) / (1 - dz);
}

static void release_pad(App *a) {
    for (int b = 0; b < PB_COUNT; b++) if (a->btn_down[b]) pad_button(a, b, 0);
    for (int i = 0; i < 4; i++) if (a->stick_keys[i]) { if (!a->attack_active) send_key(a, arrow_codes[i], 0); a->stick_keys[i] = 0; }
    a->attack_active = 0;
    a->layer_held = 0;
}

static void poll_gamepad(App *a, double dt) {
    if (!a->pad) return;
    /* left stick = cursor keys, with a little hysteresis */
    float x = SDL_GetGamepadAxis(a->pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
    float y = SDL_GetGamepadAxis(a->pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
    float on = a->cfg.deadzone + 0.1f, off = a->cfg.deadzone;
    int want[4];
    want[0] = x < -(a->stick_keys[0] ? off : on);
    want[1] = x > (a->stick_keys[1] ? off : on);
    want[2] = y < -(a->stick_keys[2] ? off : on);
    want[3] = y > (a->stick_keys[3] ? off : on);
    /* mostly horizontal: no up/down, so walking does not catch or pick up */
    if (SDL_fabsf(x) > 2.0f * SDL_fabsf(y)) want[2] = want[3] = 0;
    if (SDL_fabsf(y) > 2.0f * SDL_fabsf(x)) want[0] = want[1] = 0;
    for (int i = 0; i < 4; i++) {
        if (want[i] != a->stick_keys[i]) {
            a->stick_keys[i] = want[i];
            if (!a->attack_active) send_key(a, arrow_codes[i], want[i]);
        }
    }
    /* triggers as buttons */
    float lt = SDL_GetGamepadAxis(a->pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 32767.0f;
    float rt = SDL_GetGamepadAxis(a->pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.0f;
    pad_button(a, PB_LT, a->btn_down[PB_LT] ? lt > 0.3f : lt > 0.5f);
    pad_button(a, PB_RT, a->btn_down[PB_RT] ? rt > 0.3f : rt > 0.5f);
    /* right stick = mouse pointer */
    float rx = axis(a, SDL_GAMEPAD_AXIS_RIGHTX, 0.15f), ry = axis(a, SDL_GAMEPAD_AXIS_RIGHTY, 0.15f);
    if (rx || ry) {
        float sp = 320.0f * a->cfg.pointer_speed * (float)dt; /* full deflection: one screen width per second */
        float mag = SDL_sqrtf(rx * rx + ry * ry);
        float k = mag * mag; /* finer near the centre */
        a->ptr_fx += rx / (mag > 0 ? mag : 1) * k * sp * 2; /* the driver works in 640 units across */
        a->ptr_fy += ry / (mag > 0 ? mag : 1) * k * sp;
        int dx = (int)a->ptr_fx, dy = (int)a->ptr_fy;
        a->ptr_fx -= dx; a->ptr_fy -= dy;
        if (dx || dy) machine_mouse_move(a->m, dx, dy);
    }
}

static void set_frame_rate(App *a, double f) {
    if (f < 10) f = 10;
    if (f > 70) f = 70;
    a->cfg.frame_rate = f;
    apply_rate(a);
    char v[32]; snprintf(v, sizeof v, "%.0f", f);
    ini_set(a->ini_path, "game", "frame_rate", v);
    char msg[64]; snprintf(msg, sizeof msg, "Speed: %.0f frames per second (saved)", f);
    set_status(a, msg);
}

static void set_cycles(App *a, double c) {
    if (c < 100) c = 100;
    if (c > 100000) c = 100000;
    a->cfg.cycles = c;
    if (a->m->intro_phase == 1) a->m->saved_ips = c / 1000.0; else a->m->ips = c / 1000.0;
    char v[32]; snprintf(v, sizeof v, "%.0f", c);
    ini_set(a->ini_path, "game", "cycles", v);
    char msg[64]; snprintf(msg, sizeof msg, "Speed: %.0f cycles (saved)", c);
    set_status(a, msg);
}

static void toggle_fullscreen(App *a) {
    a->cfg.fullscreen = !a->cfg.fullscreen;
    SDL_SetWindowFullscreen(a->win, a->cfg.fullscreen);
}

int main(int argc, char **argv) {
    static App app;
    App *a = &app;
    config_defaults(&a->cfg);
    const char *bp = SDL_GetBasePath();
    snprintf(a->base, sizeof a->base, "%s", bp ? bp : "./");
    snprintf(a->ini_path, sizeof a->ini_path, "%s%s", a->base, INI_NAME);
    snprintf(a->log_path, sizeof a->log_path, "%smapped.log", a->base);
    config_load(&a->cfg, a->ini_path);
    /* an ini file of another version is rewritten in the current layout,
     * keeping the values; the old one is kept as .bak */
    {
        FILE *f = fopen(a->ini_path, "r");
        char first[128] = "";
        if (f) {
            if (!fgets(first, sizeof first, f)) first[0] = 0;
            fclose(f);
            size_t fl = strlen(first);
            while (fl && (first[fl - 1] == '\n' || first[fl - 1] == '\r')) first[--fl] = 0;
            if (strcmp(first, "; " APP_NAME " v" APP_VERSION " settings")) {
                char bak[1300]; snprintf(bak, sizeof bak, "%s.bak", a->ini_path);
                remove(bak); rename(a->ini_path, bak);
                config_write(a->ini_path, &a->cfg);
                ini_copy_section(bak, a->log_path, "mapped");   /* 0.7.0 kept them in the ini file */
            }
        }
    }
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fullscreen")) a->cfg.fullscreen = 1;
        else if (!strcmp(argv[i], "--window")) a->cfg.fullscreen = 0;
        else if (!strcmp(argv[i], "--gamedir") && i + 1 < argc) snprintf(a->cfg.gamedir, sizeof a->cfg.gamedir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--cycles") && i + 1 < argc) a->cfg.cycles = atof(argv[++i]);
        else if (!strcmp(argv[i], "--fps") && i + 1 < argc) a->cfg.frame_rate = atof(argv[++i]);
    }
    if (!a->cfg.gamedir[0]) snprintf(a->cfg.gamedir, sizeof a->cfg.gamedir, "%s", a->base);
    size_t gl = strlen(a->cfg.gamedir);
    while (gl > 1 && (a->cfg.gamedir[gl - 1] == '/' || a->cfg.gamedir[gl - 1] == '\\')) a->cfg.gamedir[--gl] = 0;

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");

    {   /* the game files: BLADE.EXE (as any case) in the game folder */
        char path[1200]; int exists = 0;
        static Machine probe; memset(&probe, 0, sizeof probe);
        snprintf(probe.gamedir, sizeof probe.gamedir, "%s", a->cfg.gamedir);
        host_resolve(&probe, GAME_EXE, path, sizeof path, &exists);
        if (!exists) {
            char msg[1600];
            snprintf(msg, sizeof msg,
                "The original Blade Warrior files were not found in:\n%s\n\n"
                "Put BladeWarrior-Enhanced.exe in the folder that contains BLADE.EXE and the "
                "EGA and CGA folders, or set gamedir= in %s.", a->cfg.gamedir, INI_NAME);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME, msg, NULL);
            return 1;
        }
    }

    SDL_WindowFlags wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (!a->cfg.renderer_sdl) {
        crtgl_set_attributes();
        a->win = SDL_CreateWindow(APP_NAME " v" APP_VERSION, a->cfg.width, a->cfg.height, wflags | SDL_WINDOW_OPENGL);
        if (a->win) {
            a->gl = crtgl_create(a->win, a->gl_error, sizeof a->gl_error);
            if (a->gl) crtgl_set_white_point(a->gl, (float)a->cfg.white_point);
            if (!a->gl) { SDL_DestroyWindow(a->win); a->win = NULL; }
        } else snprintf(a->gl_error, sizeof a->gl_error, "no OpenGL window: %s", SDL_GetError());
        char lp[1200]; snprintf(lp, sizeof lp, "%sbladewar-enhanced-gl.log", a->base);
        if (!a->gl) {
            FILE *lf = fopen(lp, "w");
            if (lf) { fprintf(lf, APP_NAME " v" APP_VERSION ": OpenGL not available, CRT shader off.\n%s\n", a->gl_error); fclose(lf); }
        } else remove(lp);
    }
    if (!a->win) {
        a->win = SDL_CreateWindow(APP_NAME " v" APP_VERSION, a->cfg.width, a->cfg.height, wflags);
        if (!a->win) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME, SDL_GetError(), NULL); return 1; }
        a->ren = SDL_CreateRenderer(a->win, NULL);
        if (!a->ren) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME, SDL_GetError(), NULL); return 1; }
        SDL_SetRenderVSync(a->ren, 1);
    }
    if (a->cfg.fullscreen) SDL_SetWindowFullscreen(a->win, true);

    for (int i = 0; i < PB_COUNT; i++) { a->act[i] = parse_action(a->cfg.pad[i]); a->act_lb[i] = parse_action(a->cfg.pad_lb[i]); }
    open_first_pad(a);

    a->m = machine_create(a->cfg.gamedir, GAME_EXE, a->cfg.adapter == 1 ? "CGA" : a->cfg.adapter == 2 ? "EGA" : a->cfg.adapter == 3 ? "VGA" : "");
    if (!a->m) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME, "Could not start " GAME_EXE, NULL); return 1; }
    a->m->ips = a->cfg.cycles / 1000.0;
    a->m->retrace_hz = a->cfg.frame_rate;
    machine_set_intro(a->m, a->cfg.intro_cycles / 1000.0);
    a->m->mouse_click_once = a->cfg.click_once;
    a->m->lightning = a->cfg.lightning;
    a->m->area_colours = a->cfg.area_colours;
    a->m->amiga_sprites = a->cfg.amiga_sprites;
    a->m->map_log = a->cfg.journal_map;
    memcpy(a->m->area_of_path, a->cfg.area_of_path, sizeof a->m->area_of_path);
    a->m->ltn_pause_lo = a->cfg.ltn_lo * 1000; a->m->ltn_pause_hi = a->cfg.ltn_hi * 1000; a->m->ltn_murk = a->cfg.ltn_murk; a->m->murk_storm = a->cfg.murk_storm;
    a->frame = calloc(640 * 480, 4);
    a->monitor_ega = -1;
    a->tempo_t0 = SDL_GetTicks();
    update_title(a);

    if (a->cfg.sound) {
        SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
        /* one device, two streams: the game's sound (filled by the main
         * loop) and the music (filled by SDL's audio thread itself, as the
         * sound card asks for more). SDL_OpenAudioDeviceStream cannot be
         * used: a device opened that way takes no second stream. */
        SDL_AudioDeviceID dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        a->audio = dev ? SDL_CreateAudioStream(&spec, &spec) : NULL;
        if (a->audio && !SDL_BindAudioStream(dev, a->audio)) { SDL_DestroyAudioStream(a->audio); a->audio = NULL; }
        if (!a->audio && dev) SDL_CloseAudioDevice(dev);
        if (a->audio) {
            machine_set_audio_rate(a->m, 44100);
            machine_set_instrument(a->m, a->cfg.instrument);
            machine_set_effects(a->m, a->cfg.effects);
            machine_set_thunder(a->m, a->cfg.thunder);
            a->m->music_on = a->cfg.music;
            machine_set_speaker_mode(a->m, a->cfg.sound == 1 ? 1 : 0);
            SDL_SetAudioStreamGain(a->audio, a->cfg.volume / 100.0f);
            a->music = music_create(44100);
            a->mus_audio = a->music ? SDL_CreateAudioStream(&spec, &spec) : NULL;
            if (a->mus_audio) {
                SDL_SetAudioStreamGetCallback(a->mus_audio, music_feed, a->music);
                SDL_SetAudioStreamGain(a->mus_audio, a->cfg.volume / 100.0f);
                if (!SDL_BindAudioStream(dev, a->mus_audio)) {
                    SDL_Log("music stream: %s", SDL_GetError());
                    SDL_DestroyAudioStream(a->mus_audio); a->mus_audio = NULL;
                }
            }
        }
    }
    if (!a->gl && !a->cfg.renderer_sdl && a->cfg.shader != SHADER_NONE)
        set_status(a, "OpenGL 3.3 not available: CRT shader off (see bladewar-enhanced-gl.log)");

    Uint64 last = SDL_GetPerformanceCounter();
    double freq = (double)SDL_GetPerformanceFrequency();
    int running = 1;
    static int16_t abuf[8192 * 2];
    while (running && !a->m->exited) {
        SDL_Event e;
        key_back_click_update(a);
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: running = 0; break;
            case SDL_EVENT_WINDOW_RESIZED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: update_layout(a); break;
            case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
                int down = e.type == SDL_EVENT_KEY_DOWN;
                SDL_Scancode sc = e.key.scancode;
                int ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
                if (down && sc == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)) { toggle_fullscreen(a); send_key(a, 0x38, 0); break; }
                if (sc == SDL_SCANCODE_F11 && !ctrl) { if (down && !e.key.repeat) toggle_fullscreen(a); break; }
                if (sc == SDL_SCANCODE_F12 && !ctrl) { if (down && !e.key.repeat) screenshot(a); break; }
                if ((sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12) && ctrl) {
                    if (down && a->cfg.frame_rate > 0) {
                        set_frame_rate(a, a->cfg.frame_rate + (sc == SDL_SCANCODE_F12 ? 1 : -1));
                        send_key(a, 0x1D, 0);
                    } else if (down) {
                        /* steps as in DOSBox: -10% / +10%, rounded to 50 */
                        double c = a->cfg.cycles * (sc == SDL_SCANCODE_F12 ? 1.1 : 1.0 / 1.1);
                        c = SDL_round(c / 50.0) * 50.0;
                        if (c == a->cfg.cycles) c += sc == SDL_SCANCODE_F12 ? 50 : -50;
                        set_cycles(a, c);
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_F6 && ctrl) {
                    if (down && !e.key.repeat) {
                        if (!a->gl) set_status(a, "The CRT shader needs OpenGL 3.3 (renderer=opengl)");
                        else {
                            a->cfg.shader = a->cfg.shader == SHADER_NONE ? SHADER_CRT_AUTO : SHADER_NONE;
                            ini_set(a->ini_path, "display", "shader", shader_to_str(a->cfg.shader));
                            a->shader_name = NULL;
                            set_status(a, a->cfg.shader != SHADER_NONE ? "CRT shader on (saved)" : "CRT shader off (saved)");
                        }
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_F3 && ctrl) {
                    if (down && !e.key.repeat) {
                        a->show_position = !a->show_position;
                        set_status(a, a->show_position ? "Position shown in the title bar (Ctrl+F3 hides it)" : "Position hidden");
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_F4 && ctrl) {
                    if (down && !e.key.repeat) {
                        if (!a->audio) set_status(a, "Sound is off (sound= in the ini file)");
                        else {
                            a->cfg.sound = a->cfg.sound == 1 ? 2 : 1;
                            machine_set_speaker_mode(a->m, a->cfg.sound == 1 ? 1 : 0);
                            ini_set(a->ini_path, "sound", "sound", a->cfg.sound == 1 ? "adlib" : "pcspeaker");
                            set_status(a, a->cfg.sound == 1 ? "Sound: AdLib (saved)" : "Sound: PC speaker (saved)");
                        }
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_F5 && ctrl) {
                    if (down && !e.key.repeat) {
                        a->cfg.monitor = a->monitor_ega ? MON_VGA : MON_EGA;
                        ini_set(a->ini_path, "display", "monitor", monitor_to_str(a->cfg.monitor));
                        set_status(a, a->cfg.monitor == MON_VGA ? "VGA monitor (saved)" : "EGA monitor (saved)");
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_ESCAPE && a->m->intro_phase == 1) {
                    if (down && !e.key.repeat) { machine_end_intro(a->m); set_status(a, "Start-up at full speed"); }
                    break;
                }
                if (machine_journal_active(a->m)) {
                    /* the journal is open: its keys; key releases still go to
                     * the game so that nothing stays held */
                    if (!down) { int xt = sdl_to_xt(sc); if (xt) send_key(a, xt, 0); break; }
                    switch (sc) {
                    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: machine_journal_key(a->m, JOURNAL_LEFT); break;
                    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: case SDL_SCANCODE_SPACE: machine_journal_key(a->m, JOURNAL_RIGHT); break;
                    case SDL_SCANCODE_S: machine_journal_key(a->m, JOURNAL_SCROLLS); break;
                    case SDL_SCANCODE_H: machine_journal_key(a->m, JOURNAL_HINTS); break;
                    case SDL_SCANCODE_M: machine_journal_key(a->m, JOURNAL_MAPPED); break;
                    case SDL_SCANCODE_TAB: case SDL_SCANCODE_DOWN: machine_journal_key(a->m, JOURNAL_TAB); break;
                    case SDL_SCANCODE_UP: machine_journal_key(a->m, JOURNAL_TAB_BACK); break;
                    case SDL_SCANCODE_J: case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER:
                        if (!e.key.repeat) machine_journal_close(a->m);
                        break;
                    default: break;
                    }
                    break;
                }
                if (down && !e.key.repeat && sc == SDL_SCANCODE_J && machine_journal_open(a->m)) break;
                if (down && !e.key.repeat && key_back_click(a, sc)) break;
                if (!down && (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_I || sc == SDL_SCANCODE_J || sc == SDL_SCANCODE_ESCAPE) && (a->mouse_btn_key || a->pending_sc)) break;
                if (e.key.repeat) break; /* the emulated BIOS repeats held keys itself */
                int xt = sdl_to_xt(sc);
                if (xt) send_key(a, xt, down);
                break;
            }
            case SDL_EVENT_MOUSE_MOTION: {
                if (!a->cfg.mouse || a->dst.w <= 0) break;
                float d = SDL_GetWindowPixelDensity(a->win);
                double fx = (e.motion.x * d - a->dst.x) / a->dst.w, fy = (e.motion.y * d - a->dst.y) / a->dst.h;
                if (fx < 0) fx = 0; if (fx > 0.9999) fx = 0.9999;
                if (fy < 0) fy = 0; if (fy > 0.9999) fy = 0.9999;
                machine_mouse_abs(a->m, fx, fy);
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
                if (!a->cfg.mouse) break;
                int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : (e.button.button == SDL_BUTTON_RIGHT ? 2 : (e.button.button == SDL_BUTTON_MIDDLE ? 4 : 0));
                if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) a->mouse_btn_host |= bit; else a->mouse_btn_host &= ~bit;
                update_mouse_buttons(a);
                break;
            }
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                release_pad(a);
                a->mouse_btn_host = 0; update_mouse_buttons(a);
                break;
            case SDL_EVENT_GAMEPAD_ADDED: open_first_pad(a); break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                if (a->pad && SDL_GetGamepadID(a->pad) == e.gdevice.which) {
                    release_pad(a);
                    SDL_CloseGamepad(a->pad); a->pad = NULL;
                    set_status(a, "Gamepad disconnected");
                    open_first_pad(a);
                }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if (a->pad && e.gbutton.which == SDL_GetGamepadID(a->pad)) {
                    if (e.gbutton.button == SDL_GAMEPAD_BUTTON_START && a->m->intro_phase == 1) {
                        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) { machine_end_intro(a->m); set_status(a, "Start-up at full speed"); }
                        break;
                    }
                    pad_button(a, e.gbutton.button, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
                }
                break;
            default: break;
            }
        }
        /* hide the Windows pointer over the picture: the game draws its own */
        if (a->cfg.mouse) {
            float mx, my; SDL_GetMouseState(&mx, &my);
            float d = SDL_GetWindowPixelDensity(a->win);
            int over = (SDL_GetWindowFlags(a->win) & SDL_WINDOW_MOUSE_FOCUS) && mx * d >= a->dst.x && my * d >= a->dst.y &&
                       mx * d < a->dst.x + a->dst.w && my * d < a->dst.y + a->dst.h;
            if (over) SDL_HideCursor(); else SDL_ShowCursor();
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (now - last) / freq;
        last = now;
        if (dt > 0.25) dt = 0.25;
        /* frame pacing: with vsync each loop is one monitor frame; advance the
         * emulation by exactly that, so that a game frame comes every n
         * monitor frames. The emulated clock is kept within 40 ms of the real
         * one by now and then running one step less or more. */
        a->pace_avg = a->pace_avg * 0.95 + dt * 0.05;
        if (SDL_GetTicks() >= a->refresh_check) { a->refresh_check = SDL_GetTicks() + 1000; check_refresh(a); }
        double edt = dt;
        if (a->pace_n) {
            double step = 1.0 / a->refresh;
            if (dt > 3 * step) { a->pace_wall = a->pace_emu = 0; }   /* a stall: follow the clock */
            else {
                a->pace_wall += dt;
                /* whole monitor frames since the last loop: one with vsync, more
                 * when the computer missed a refresh (then the emulation must
                 * keep up, or the sound runs dry and stutters) */
                int k = (int)(dt / step + 0.5); if (k < 1) k = 1;
                double ahead = a->pace_emu + k * step - a->pace_wall;
                edt = ahead > 0.04 ? (k - 1) * step : ahead < -0.04 ? (k + 1) * step : k * step;
                a->pace_emu += edt;
                if (a->pace_wall > 60) { a->pace_wall -= 60; a->pace_emu -= 60; }
            }
        }
        poll_gamepad(a, dt);
        if (getenv("BWE_DEBUG_POS")) a->show_position = 1;
        if (getenv("BWE_DEBUG_AUTOPLAY")) { /* test hook: choose VGA, start the game, walk right */
            static int step;
            double t = a->m->time_us / 1e6;
            if (step == 0 && t > 2.5) { machine_mouse_abs(a->m, 0.48, 0.54); step++; }
            else if (step == 1 && t > 3.0) { machine_mouse_buttons(a->m, 1); step++; }
            else if (step == 2 && t > 3.2) { machine_mouse_buttons(a->m, 0); step = 10; }
            else if (step == 10 && t > 32.0) { machine_mouse_abs(a->m, 0.5, 0.45); step++; }
            else if (step == 11 && t > 32.5) { machine_mouse_buttons(a->m, 1); step++; }
            else if (step == 12 && t > 32.7) { machine_mouse_buttons(a->m, 0); step++; }
            else if (step == 13 && t > 40.0) { send_key(a, 0x14D, 1); step++; }
            if (getenv("BWE_DEBUG_JOURNAL") && step == 14 && t > atof(getenv("BWE_DEBUG_JOURNAL"))) { send_key(a, 0x14D, 0); fprintf(stderr, "[journal] %d\n", machine_journal_open(a->m)); step++; }
        }
        if (!machine_journal_active(a->m)) machine_run(a->m, edt * 1e6);
        if (a->mus_audio) music_set_want(a->music, a->m->mus_want);
        if (a->m->music_changed) {   /* Music toggled in the game's Options menu: keep it */
            a->m->music_changed = 0; a->cfg.music = a->m->music_on;
            config_write(a->ini_path, &a->cfg);
        }
        /* the journal's map: places visited, kept per save game in mapped.log,
         * so that the save games stay as the game makes them */
        if (a->m->gam_event && !a->cfg.journal_map) a->m->gam_event = 0;
        if (a->m->gam_event) {
            char key[24]; snprintf(key, sizeof key, "%s", a->m->gam_name);
            if (a->m->gam_event == 1) {
                char hex[80]; for (int i = 0; i < 16; i++) snprintf(hex + i * 4, 5, "%04x", a->m->visited[i]);
                ini_set(a->log_path, "mapped", key, hex);
            } else {
                char hex[128] = "";
                memset(a->m->visited, 0, sizeof a->m->visited);
                if (ini_get(a->log_path, "mapped", key, hex, sizeof hex) && strlen(hex) >= 64)
                    for (int i = 0; i < 16; i++) { char h[5] = {hex[i * 4], hex[i * 4 + 1], hex[i * 4 + 2], hex[i * 4 + 3], 0}; a->m->visited[i] = (uint16_t)strtoul(h, NULL, 16); }
            }
            a->m->gam_event = 0;
        }

        if (a->audio) {
            /* A cushion of sound in the queue bridges a moment in which the
             * computer is busy (opening the game's files at start-up, say):
             * afterwards the emulation catches up and refills it. While the
             * music plays (start-up, menus) the cushion is large, 150 ms; in
             * the game it is kept small, so that the sound effects follow the
             * picture closely. */
            const int bytes_per_ms = 44100 * 4 / 1000;
            int menu = a->m->intro_phase == 1 || a->m->main_menu;
            int cushion = menu ? 150 : 60, most = menu ? 250 : 80;
            int queued = SDL_GetAudioStreamQueued(a->audio);
            if (queued < 5 * bytes_per_ms) {
                static int16_t silence[44100 / 1000 * 150 * 2];
                SDL_PutAudioStreamData(a->audio, silence, cushion * bytes_per_ms);
                queued += cushion * bytes_per_ms;
            }
            int n;
            while ((n = machine_audio_pull(a->m, abuf, 8192)) > 0) {
                if (queued < most * bytes_per_ms) { SDL_PutAudioStreamData(a->audio, abuf, n * 4); queued += n * 4; }
            }
        }
        { static int last_phase = -1; if (a->m->intro_phase != last_phase) { last_phase = a->m->intro_phase; update_title(a); if (getenv("BWE_DEBUG_AUTOPLAY")) fprintf(stderr, "[phase] %d at %.1f s ips=%.1f hz=%.0f\n", last_phase, a->m->time_us / 1e6, a->m->ips, a->m->retrace_hz); } }
        Uint64 tnow = SDL_GetTicks();
        if (tnow - a->tempo_t0 >= 1000) {
            a->tempo = (a->m->time_us - a->tempo_emu0) / 1000.0 / (double)(tnow - a->tempo_t0);
            a->tempo_emu0 = a->m->time_us;
            a->tempo_t0 = tnow;
            update_title(a);
        }
        present(a);
        double frame = (SDL_GetPerformanceCounter() - now) / freq;
        if (frame < 0.004) SDL_Delay(2);
    }
    if (a->gl) crtgl_destroy(a->gl);
    machine_destroy(a->m);
    SDL_Quit();
    return 0;
}

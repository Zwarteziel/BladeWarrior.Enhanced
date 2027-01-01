/* Blade Warrior Enhanced - its own settings in the settings menu (Ctrl+M;
 * core/host/menu.h). The settings of the core are in the core; the values and
 * their defaults come from ini_read and ini_write in game.c, and menu_changed
 * there carries a new value out. To add a setting: a line in ini_write and
 * ini_read, one here, and one in settings_apply. GPL-3.0-or-later. */
#include "bw_menu.h"

#define ON_OFF "off=off|on=on"

const MenuItem bw_menu[] = {
    {"Display", "display", "monitor", "Monitor", "auto=auto|vga=VGA|ega=EGA", .help =
        "For the CRT shader. VGA draws every line twice, EGA once and in EGA colours. auto = VGA once the game uses VGA colours. Ctrl+F1 switches it."},

    /* ---- Graphics */
    {"Graphics", "game", "area_colours", "Amiga backgrounds", ON_OFF, .help =
        "On the Amiga the sky has other colours on every path, such as grey-blue, sepia or red. off = always the blue of the DOS version. Needs VGA."},
    {"Graphics", "game", "amiga_sprites", "Amiga ingredients", ON_OFF, .help =
        "The mandrake is red, as on the Amiga, and the spikes stand on the ground. Needs VGA."},
    {"Graphics", "game", "lightning", "Lightning", ON_OFF, .help =
        "Lightning lights up the sky, as in the Amiga version. off = as in the DOS version."},
    {"Graphics", "game", "lightning_pause", "Time between flashes", "3-8=3 - 8 s|6-20=6 - 20 s|15-40=15 - 40 s|30-90=30 - 90 s", .help =
        "The time between two bursts of lightning while Murk is far away."},
    {"Graphics", "game", "lightning_murk", "Storm follows Murk", ON_OFF, .help =
        "As on the Amiga: the closer Murk is, the more lightning there is."},
    {"Graphics", "game", "murk_storm", "Original Murk storm", ON_OFF, .help =
        "The DOS version: near Murk, the moon and part of the sky flash white or blue. The Amiga has more lightning instead: see Storm follows Murk."},
    {"Graphics", "game", "adapter", "Graphics card", "vga=VGA|ega=EGA|cga=CGA|menu=ask", .flags = MENU_RESTART, .help =
        "The graphics card the game draws for; ask = the game asks at the start. The Amiga colours need VGA."},
    {"Graphics", "game", "frame_rate", "Frame rate", NULL, 0, 200, 1, " fps", .help =
        "The speed of the game: 20 as on a turbo XT, 25 as on a 286 or an Amiga, 70 as on a fast PC. 0 = CPU speed decides. Ctrl+F11 and Ctrl+F12 change it."},

    /* ---- Sound; its menu line only says what plays it, as the sound device
     * is opened at the start: sound=off is for the ini file */
    {"Sound", "game", "sound", "Sound", "adlib=AdLib|speaker=PC speaker", .help =
        "AdLib plays the effects of the game with a softer instrument. PC speaker = as in 1991. For no sound, set the volume to 0. Ctrl+F4 switches it."},
    {"Sound", "game", "instrument", "AdLib instrument", "clarinet=clarinet|flute=flute|organ=organ|marimba=marimba", .after = "sound", .help =
        "What plays the effects of the game. clarinet is hollow, flute soft, organ full, and marimba dies away."},
    {"Sound", "game", "effects", "New sound effects", ON_OFF, .after = "instrument", .help =
        "The swish of the sword, metal on metal, and the bag when you pick something up, after the Amiga version. AdLib only."},
    {"Sound", "game", "thunder", "Thunder", ON_OFF, .after = "effects", .help =
        "Thunder after the lightning, louder when Murk is near. AdLib only."},
    {"Sound", "game", "music", "Title music", ON_OFF, .after = "thunder", .help =
        "A new theme at the start and in the main menu. The original has no music. It is in the Options menu of the game too."},

    /* ---- Gameplay */
    {"Gameplay", "game", "journal_map", "Map in the journal", ON_OFF, .help =
        "The journal (J, then M) shows where you have been and the gates you have seen. Kept for every saved game."},
    {"Gameplay", "game", "click_once", "One press, one action", MENU_ONOFF, .help =
        "A click or Enter does one thing, however long you hold it. off = as the original, where one press could change an option several times."},

    /* ---- System */
    {"System", "game", "mips", "CPU speed", NULL, 1, 400, 1, " MIPS", .help =
        "The speed of the emulated processor. 40 is enough for every frame. Only with frame rate 0 does it set the speed of the game: 1 is about a 286."},
    {"System", "game", "intro_cycles", "Start-up speed", NULL, 0, 3000, 150, " cycles", .flags = MENU_RESTART, .help =
        "How long the logo and the title stay. 1200 is a 286 (about 20 s), 750 a turbo XT, 0 as fast as it can. Esc skips them."},
    {0}
};

/* the colours of "custom" in this game: the night sky of the first path,
 * the parchment of its menus and the green of their leaves. The default; the player can
 * change them in the menu */
const char bw_menu_custom[] =
    "window=#0b0d0c window_line=#4f9a4a title=#f4f1e4 title_back=#0b0d0c panel=#0b0d0c line=#4f9a4a tab=#8fb78a "
    "tab_on=#14100a tab_back=#d9d3bd text=#c9c4b2 value=#ffffff select=#14100a select_back=#d9d3bd head=#7fd072";

/* what a button can do: the keys of the game */
const char bw_menu_actions[] =
    "CTRL=Attack, held|CTRL+UP=Overhead slash|CTRL+LEFT=Low slash|CTRL+RIGHT=High thrust|CTRL+DOWN=Low thrust|"
    "SPACE=Shoot|PGUP=Enter gate|M=Map|I=Inventory|J=Journal|"
    "F1=Spell 1|F2=Spell 2|F3=Spell 3|F4=Spell 4|F5=Spell 5|F6=Spell 6|F7=Spell 7|F8=Spell 8|F9=Spell 9|F10=Spell 10|"
    "LEFT=Left|RIGHT=Right|UP=Up|DOWN=Down|click=Mouse click|ENTER=Enter|ESC=Esc|layer=Second layer|none=nothing";

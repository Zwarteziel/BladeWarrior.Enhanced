/* Blade Warrior Enhanced - what the game profile adds to the emulated PC of
 * ZWZ.DOS.Enhanced.Core: the state it keeps and the parts that share it.
 * GPL-3.0-or-later. */
#ifndef BW_H
#define BW_H
#include <stdint.h>
#include <stddef.h>
#include "machine.h"

enum { SFX_SWING = 0, SFX_HIT, SFX_SWING_SHORT, SFX_HURT, SFX_THUNDER_FAR, SFX_THUNDER_NEAR, SFX_THUNDER_CLOSE, SFX_THUNDER_FAR2, SFX_THUNDER_NEAR2, SFX_THUNDER_CLOSE2,
       SFX_THUNDER_AMIGA_FAR, SFX_THUNDER_AMIGA_FAR2, SFX_THUNDER_AMIGA_NEAR, SFX_THUNDER_AMIGA_CLOSE,
       SFX_THUNDER_AMIGA_CLOSE2, SFX_THUNDER_AMIGA_NEAR2,
       SFX_PICK_AIR, SFX_PICK_GROUND, SFX_PLOF, SFX_PICK_GROUND2, SFX_COUNT };
#define SFX_IS_THUNDER(id) ((id) >= SFX_THUNDER_FAR && (id) <= SFX_THUNDER_AMIGA_NEAR2)

enum { SCREEN_OTHER = 0, SCREEN_LAB, SCREEN_MAP, SCREEN_INVENTORY, SCREEN_SCROLL, SCREEN_TRADE, SCREEN_TOWER };
#define SCREEN_PICS 7
enum { JOURNAL_LEFT, JOURNAL_RIGHT, JOURNAL_SCROLLS, JOURNAL_HINTS, JOURNAL_TAB, JOURNAL_MAPPED, JOURNAL_TAB_BACK };
enum { AREA_DOS = 0, AREA_GREYBLUE, AREA_SEPIA, AREA_GREYGREEN, AREA_RED, AREA_LAVENDER, AREA_GREEN, AREA_MAUVE, AREA_ROSE, AREA_BLUSH, AREA_PALETTES };
enum { ADL_CLARINET = 0, ADL_FLUTE, ADL_ORGAN, ADL_MARIMBA, ADL_INSTRUMENTS };

/* the settings of the game profile (the ini file's [game] section) */
typedef struct {
    double intro_cycles;  /* speed of the start-up in cycles (1000 = 1 MIPS); 0 = full speed */
    int adapter;          /* 0 = the game's adapter menu, 1 CGA, 2 EGA, 3 VGA */
    int lightning, ltn_murk, murk_storm, area_colours, amiga_sprites, journal_map;
    double ltn_lo, ltn_hi;   /* seconds */
    int area_of_path[16];
    int instrument, effects, thunder, music;
    int click_once;
} BwConfig;
extern BwConfig BC;

/* the state the profile keeps beside the emulated PC */
typedef struct {
    uint16_t game_ds;                    /* the game's data segment */
    /* start-up at the speed of an old PC (machine.phase_ips) */
    double intro_ips; int intro_phase;   /* 0 adapter menu, 1 intro, 2 done */
    int mode_sets, adapter_given, menu_reached;
    /* lightning */
    int lightning, ltn_left, sky_visible, sky_flash_ci, sky_hold;
    double ltn_next, ltn_on_until; uint32_t ltn_seed;
    double ltn_pause_lo, ltn_pause_hi; int ltn_murk;
    int murk_dist; double murk_check_t; int ltn_bursts;
    /* colours */
    int area_colours; int area_of_path[16];
    int amiga_sprites; uint32_t sheet_addr; int sheet_scan; uint8_t mandrake_done[4 * 160], mandrake_orig[4 * 160];
    uint32_t spikes_addr; int spikes_scan; uint8_t spikes_done[8 * 61], spikes_orig[8 * 61];
    int hades_visible, murk_storm;
    int area_cur, area_from; double area_t0; float area_mix[4][3];
    uint8_t *screen_img[8]; int screen_planes[8]; int screen_tried, screen, screen_pic;
    /* journal */
    int journal, jr_loaded, jr_tab, jr_page[2], jr_count[2], jr_trade_len;
    uint8_t *jr_map, *jr_marks, *jr_scroll, *jr_font, *jr_trade;
    const char *jr_text[2][32];
    uint16_t visited[16]; int gam_event, map_log; char gam_name[16];
    /* the speaker tones on the AdLib, the new effects, thunder */
    int adl_ready, adl_on, adl_ch, adl_instr, spk_mode_seen; uint16_t adl_reload; uint8_t adl_b0;
    int effects, thunder;
    int sfx_active[SFX_COUNT]; double sfx_start[SFX_COUNT]; int sfx_quiet[SFX_COUNT];
    double thunder_at; int thunder_kind, thunder_quiet;
    int pick_active, pick_step, sfx_in_pick, last_reach; uint16_t pick_prev; double pick_start;
    uint32_t sfx_rng; uint16_t sfx_prev_ptr; int sfx_in_hit, sfx_in_hurt, sfx_prev_atk;
    uint64_t spell_icount;               /* when a flying spell last hit something */
    /* music and the menus */
    int music_on, music_changed, mus_want, main_menu; double menu_left_us;
    uint16_t opt_ds; int menus_patched;
    int show_position;                   /* Ctrl+F3 */
} BwState;
extern BwState B;

/* address hooks (cpu.hook_lin) */
enum { HOOK_MAIN_MENU = 0, HOOK_OPTIONS, HOOK_SPELL_HIT };

/* sound.c */
void bw_adl_patch(Machine *m);
void bw_set_instrument(Machine *m, int instr);
void bw_set_effects(Machine *m, int on);
void bw_set_thunder(Machine *m, int on);
void bw_speaker_mode_changed(Machine *m);
int bw_sfx_poll(Machine *m);
void bw_speaker_to_opl(Machine *m, int pit);
void bw_audio_tick(Machine *m);
void bw_music_update(Machine *m);
void bw_sfx_play(Machine *m, int id);
extern const struct GameAudio bw_music_audio;

/* world.c */
void bw_intro_event(Machine *m, int ev);   /* 0 = video mode set, 1 = mouse call */
void bw_end_intro(Machine *m);
void bw_music_line(Machine *m);            /* Music in the Options menu of the game */
void bw_menu_hook(Machine *m, int k);
void bw_palette(Machine *m, uint32_t pal[16], const uint32_t *ci, int w, int h);
int bw_position(Machine *m, int *path, int *place, int *murk_path, int *murk_place, int *murk_dist);
int bw_menu_screen(void);
void bw_set_amiga_sprites(Machine *m, int on);
uint32_t bw_area_rgb(Machine *m, int path, int slot);
uint8_t *bw_pol_block(Machine *m, const char *dospath, int index, size_t want);

/* journal.c */
int bw_journal_open(Machine *m);
void bw_journal_close(void);
void bw_journal_key(int key);
int bw_journal_render(Machine *m, uint32_t *rgba);

#endif

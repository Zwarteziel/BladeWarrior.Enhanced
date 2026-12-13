/* SWOTL Enhanced - emulated PC: memory, BIOS/DOS services, timer, keyboard,
 * VGA, AdLib/OPL2, joystick and mouse. GPL-3.0-or-later. */
#ifndef SWOTL_MACHINE_H
#define SWOTL_MACHINE_H
#include <stdint.h>
#include <stdio.h>
#include "cpu.h"
#include "../third_party/opl3.h"

#define MAX_FILES 40
#define AUDIO_RING 32768

enum { SFX_SWING = 0, SFX_HIT, SFX_SWING_SHORT, SFX_HURT, SFX_THUNDER_FAR, SFX_THUNDER_NEAR, SFX_THUNDER_CLOSE, SFX_THUNDER_FAR2, SFX_THUNDER_NEAR2, SFX_THUNDER_CLOSE2,
       SFX_THUNDER_AMIGA_FAR, SFX_THUNDER_AMIGA_FAR2, SFX_THUNDER_AMIGA_NEAR, SFX_THUNDER_AMIGA_CLOSE,
       SFX_THUNDER_AMIGA_CLOSE2, SFX_THUNDER_AMIGA_NEAR2,
       SFX_PICK_AIR, SFX_PICK_GROUND, SFX_PLOF, SFX_PICK_GROUND2, SFX_COUNT };
#define SFX_IS_THUNDER(id) ((id) >= SFX_THUNDER_FAR && (id) <= SFX_THUNDER_AMIGA_NEAR2)

typedef struct Machine {
    CPU cpu;
    uint8_t *mem;
    char gamedir[1024];
    int log_level;
    FILE *log;

    /* time (virtual, microseconds) */
    double time_us;
    double clock_base;       /* real time (seconds since 1970) when the emulated clock started */
    double ips;              /* instructions per microsecond */
    double slice_t0;         /* time at start of the current CPU slice */
    uint64_t slice_ic0;
    int in_slice;
    double slice_deadline;

    /* PIC */
    uint8_t pic_imr, pic_irr, pic_isr, pic_icw_step;

    /* PIT */
    uint16_t pit_reload[3];
    uint8_t pit_mode[3], pit_rw[3], pit_wstate[3], pit_rstate[3];
    uint16_t pit_latch[3]; int pit_latched[3];
    double pit_start_us[3];
    double next_irq0_us;
    uint8_t port61;

    /* keyboard */
    uint8_t kbq[256]; int kbq_head, kbq_tail;
    uint8_t kb_data;
    double kb_next_us;

    /* VGA */
    int vmode;
    uint8_t dac[256][3];
    uint8_t dac_widx, dac_ridx, dac_wcomp, dac_rcomp, dac_mask, dac_state;
    uint8_t seq_idx, seq[8];
    uint8_t gc_idx, gc[16];
    uint8_t crtc_idx, crtc[32];
    uint8_t attr_idx, attr[32]; int attr_flip;
    uint8_t misc;
    uint8_t cga_mode, cga_color;  /* ports 3D8h / 3D9h */
    uint8_t last_flip;
    double retrace_hz;         /* 0 = real monitor (70 Hz) */
    /* lightning in the sky (Amiga version): 0 off, 1 now and then, 2 storm */
    int lightning, ltn_left, sky_visible, sky_flash_ci, sky_hold;
    double ltn_next, ltn_on_until;
    uint32_t ltn_seed;
    double ltn_pause_lo, ltn_pause_hi;   /* ms between bursts while Murk is far */
    int ltn_murk;                        /* 1 = more lightning when Murk comes near */
    int murk_dist; double murk_check_t;  /* steps from the knight to Murk, -1 unknown */
    int ltn_bursts;
    uint16_t game_ds;                    /* the game's data segment */
    /* colours per area (VGA only): palette for each of the 16 paths */
    int area_colours; int area_of_path[16];
    int amiga_sprites; uint32_t sheet_addr; int sheet_scan; uint8_t mandrake_done[4 * 160];
    uint32_t spikes_addr; int spikes_scan; uint8_t spikes_done[8 * 61];
    int hades_visible; int murk_storm;
    uint8_t *screen_img[8]; int screen_planes[8]; int screen_tried, screen, screen_pic;   /* recognised pictures (SCREEN_...) */
    /* journal (journal.c) */
    int journal, jr_loaded, jr_tab, jr_page[2], jr_count[2], jr_trade_len;
    uint8_t *jr_map, *jr_marks;
    /* places the knight has been (bit q of visited[p] = path p, place q),
     * kept per save game by the frontend (gam_event: 1 saved, 2 loaded) */
    uint16_t visited[16]; int gam_event, map_log; char gam_name[16];
    uint8_t *jr_scroll, *jr_font, *jr_trade;
    const char *jr_text[2][32];
    int menu_reached;          /* the main menu has appeared: the title screen is over */
    int area_cur, area_from; double area_t0; float area_mix[4][3];
    /* Intro (logo and title screen) at the speed of an old PC: from the
     * adapter choice until the main menu first asks for the mouse */
    double intro_ips;          /* 0 = no separate intro speed */
    int intro_phase;           /* 0 adapter menu, 1 intro, 2 done */
    int mode_sets;
    int adapter_given;         /* adapter on the command line: no adapter menu */
    double saved_ips, saved_retrace_hz;
    double idle_until;         /* CPU sleeps until then (retrace wait loop skipped) */
    uint64_t last_3da_ic; int poll_3da_run;
    uint64_t idle_skipped_us;
    uint64_t flip_count;       /* page flips (CRTC start address changes) */
    uint8_t latch[4];
    uint8_t *vram;           /* 4 planes x 64K, used when unchained */
    int planar;
    int frame_count;
    uint32_t palette_rgba[256];

    /* mouse */
    int mouse_present;
    int mouse_x, mouse_y, mouse_buttons, mouse_shown;
    int mouse_minx, mouse_maxx, mouse_miny, mouse_maxy;
    int mouse_press_cnt[3], mouse_rel_cnt[3];
    int mouse_press_x[3], mouse_press_y[3], mouse_rel_x[3], mouse_rel_y[3];
    int mouse_mickey_x, mouse_mickey_y;
    /* one click = one action: the game acts on every frame in which it sees
     * a button down, so a new press is shown to it for one frame only */
    int mouse_click_once;      /* 1 = on (default) */
    int mouse_keep_on_reset;   /* 1 = a driver reset does not centre the pointer */
    int mouse_reset_done;
    int mouse_phys;            /* buttons really held */
    int mouse_shown_btn;       /* buttons the game may see */
    int mouse_seen[3];         /* the game has seen this press */
    uint64_t mouse_seen_ic[3];
    uint64_t mouse_seen_frame[3], mouse_seen_dos[3];
    uint64_t dos_calls;        /* INT 21h calls other than the time of day */
    uint64_t retrace_count; int saw_retrace;
    double mouse_last_poll_us;   /* when the game last asked for the mouse */

    /* joystick (axes in -1..1) */
    float joy_axis[4];
    uint8_t joy_buttons;     /* bit set = pressed */
    double joy_trigger_us;
    uint64_t joy_reads, joy_triggers, joy_reads_at_trigger;
    /* automatic answer to the game's start-up joystick calibration */
    int joy_autocal, joy_cal_step;
    double joy_cal_t; uint64_t joy_cal_trig;
    float joy_cal_x, joy_cal_y; int joy_cal_btn;

    /* OPL2 */
    opl3_chip opl;
    uint8_t opl_index;
    uint8_t opl_timer1, opl_timer2, opl_ctrl;
    double opl_t1_start, opl_t2_start;
    int16_t audio_ring[AUDIO_RING * 2];
    uint32_t audio_wpos, audio_rpos;
    double audio_rate;
    double audio_gen_pos;    /* samples generated (fractional bookkeeping) */
    /* PC speaker */
    int spk_on;
    int spk_mode;              /* 0 = PC speaker, 1 = played on the AdLib (OPL2), 2 = off */
    int adl_on; uint16_t adl_reload; uint8_t adl_b0; int adl_ch;
    int adl_instr;             /* ADL_* */
    /* new AdLib sound effects (sword swing, hitting an enemy), see sfx_poll */
    int effects;               /* 1 = on (AdLib mode only) */
    int sfx_active[SFX_COUNT]; double sfx_start[SFX_COUNT]; int sfx_quiet[SFX_COUNT]; /* extra attenuation */
    int thunder;               /* 1 = thunder after the lightning (AdLib mode) */
    double thunder_at; int thunder_kind, thunder_quiet;
    /* music on the OPL3 (title theme, start-up and main menu) */
    int music_on;              /* setting: music enabled (ini music=, the Options menu) */
    int music_changed;         /* set when the Options menu toggled music_on (for the ini) */
    int mus_want, main_menu;   /* the music is wanted (played by music.c) */
    double menu_left_us;
    uint32_t opt_hook_ip, opt_ds;   /* the patched Options menu */
    int pick_active, pick_step, sfx_in_pick, last_reach; uint16_t pick_prev; double pick_start;  /* the pick-up tune, lower and faster */
    double sfx_next;           /* audio_gen_pos of the next register update */
    uint32_t sfx_rng;
    uint16_t sfx_prev_ptr; int sfx_in_hit, sfx_in_hurt, sfx_prev_atk;

    /* DOS */
    FILE *files[MAX_FILES];
    char filenames[MAX_FILES][260];
    uint16_t psp_seg, env_seg;
    uint16_t dta_seg, dta_off;
    char cwd[128];           /* DOS current dir, without drive, e.g. "" or "FE" */
    uint16_t last_error;
    uint8_t dos_ext_pending;  /* scan code owed after a 0 from INT 21h input */
    int exited, exit_code;
    /* find first/next */
    char find_pattern[260];
    char find_dir[1024];
    int find_index;
    uint8_t find_attr;

    /* stats */
    uint64_t int_count[256];
    uint64_t lost_ticks, ticks_raised;
    uint64_t stat_3da, stat_dac;
    double sig_scan_us;      /* last search for the frame-present routine */
    uint64_t frames_seen; double last_frame_us;

    /* BIOS-style key repeat (typematic) for the most recently pressed key */
    int typ_code;            /* scancode | 0x100 for E0 keys, 0 = none */
    double typ_next_us, typ_rate_hz, typ_delay_us;
} Machine;

Machine *machine_create(const char *gamedir, const char *exe, const char *args);
void machine_destroy(Machine *m);
/* run for 'us' microseconds of emulated time */
void machine_run(Machine *m, double us);

/* input (XT set-1 scancodes; for extended keys pass 0xE0 prefix as 'ext') */
void machine_key(Machine *m, int scancode, int ext, int down);
void machine_mouse_move(Machine *m, int dx, int dy);
void machine_mouse_abs(Machine *m, double fx, double fy); /* 0..1 */
void machine_mouse_buttons(Machine *m, int buttons);
int machine_mouse_visible(Machine *m);
void machine_intro_event(Machine *m, int ev); /* 0 = video mode set, 1 = mouse call */
void machine_set_intro(Machine *m, double ips);
void machine_end_intro(Machine *m);
int machine_position(Machine *m, int *path, int *place, int *murk_path, int *murk_place, int *murk_dist);
enum { SCREEN_OTHER = 0, SCREEN_LAB, SCREEN_MAP, SCREEN_INVENTORY, SCREEN_SCROLL, SCREEN_TRADE, SCREEN_TOWER };
#define SCREEN_PICS 7
/* the full-screen picture now shown (SCREEN_...), recognised in 320x200 16-colour mode */
int machine_screen(Machine *m);
/* 1 on a menu-like screen: the menus and messages (scroll), map, inventory,
 * laboratory and trade screen (EGA/VGA) */
int machine_menu_screen(Machine *m);
/* The journal (J): scrolls found and wizard hints heard, on the game's scroll
 * picture. Open only in the world (VGA/EGA); the frontend stops running the
 * machine while it is open. */
enum { JOURNAL_LEFT, JOURNAL_RIGHT, JOURNAL_SCROLLS, JOURNAL_HINTS, JOURNAL_TAB, JOURNAL_MAPPED, JOURNAL_TAB_BACK };
/* RGB of colour `slot` (0 darkest - 3 white) of the sky on path p, as shown */
uint32_t machine_area_rgb(Machine *m, int path, int slot);
int machine_journal_open(Machine *m);
void machine_journal_close(Machine *m);
int machine_journal_active(Machine *m);
void machine_journal_key(Machine *m, int key);
int machine_journal_render(Machine *m, uint32_t *rgba);
enum { AREA_DOS = 0, AREA_GREYBLUE, AREA_SEPIA, AREA_GREYGREEN, AREA_RED, AREA_LAVENDER, AREA_GREEN, AREA_MAUVE, AREA_ROSE, AREA_BLUSH, AREA_PALETTES };
void machine_set_speaker_mode(Machine *m, int mode);
enum { ADL_CLARINET = 0, ADL_FLUTE, ADL_ORGAN, ADL_MARIMBA, ADL_INSTRUMENTS };
void machine_set_instrument(Machine *m, int instr);
void machine_set_effects(Machine *m, int on);
void machine_set_thunder(Machine *m, int on);
void machine_set_music(Machine *m, int on);
void machine_joystick(Machine *m, float x, float y, float x2, float y2, int buttons);

/* render current display into 640x400 or 320x200 RGBA; returns 1 if valid */
int machine_render(Machine *m, uint32_t *rgba, int *w, int *h);
/* pull audio frames (stereo s16); returns frames written */
int machine_audio_pull(Machine *m, int16_t *out, int frames);

void machine_logf(Machine *m, int level, const char *fmt, ...);
/* 1 while the game is using the mouse (menus, map), 0 in flight */
int machine_mouse_active(Machine *m);
/* number of 3D frames the game has presented so far (VGA driver present calls) */
uint64_t machine_frames(Machine *m);
/* 1 while the 3D view is running (flight or replay): the game presented a
 * 3D frame in the last half second. The game also polls the mouse in flight
 * (mouse flying), so mouse polling cannot tell menus from flight. */
int machine_in_3d(Machine *m);

#endif

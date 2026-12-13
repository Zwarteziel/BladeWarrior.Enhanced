/* Blade Warrior Enhanced - the title theme on an OPL3 of its own, played
 * from the audio thread, so that a busy moment in the main thread (opening
 * files, the window appearing) cannot make it stutter. GPL-3.0-or-later. */
#ifndef BWE_MUSIC_H
#define BWE_MUSIC_H
#include <stdint.h>
typedef struct MusicPlayer MusicPlayer;
MusicPlayer *music_create(int rate);
void music_destroy(MusicPlayer *p);
void music_set_want(MusicPlayer *p, int want);   /* any thread: play (1) or fade out (0) */
int music_playing(MusicPlayer *p);               /* any thread */
void music_render(MusicPlayer *p, int16_t *out, int frames);   /* the audio thread: stereo */
#endif

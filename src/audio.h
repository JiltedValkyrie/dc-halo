#ifndef DCE_AUDIO_H
#define DCE_AUDIO_H
#include <stddef.h>
#include <stdint.h>
#include "menu.h"

void audio_init(void);
void audio_shutdown(void);   /* stops the music and the sound stream so another user of the AICA stream (the opening cutscene) can run; audio_init() again afterwards */
void audio_update(const menu_t *menu, menu_sound_t event);   /* the menu loop: volume from the menu, one pump, the menu effect */
void audio_poll(void);       /* one pump of the music stream (menu, viewer frame): AICA refill from the read-ahead, then at most one 64 KB top-up read */
int audio_music_ready(void);

/* ---- music for the viewer (and any caller that keeps the stream alive through a load) ---- */
void audio_music_loading_tick(void);   /* loading_set_tick(audio_music_loading_tick): the same pump with 128 KB top-ups, so the model reads are interrupted half as often */
void audio_music_set_volume(int volume);   /* 0..255 (the menu's music_volume x 255 / 10, 0 when music is off); applied at the next pump, kept across tracks */
int audio_music_menu_volume(const menu_t *menu);
int audio_music_track_count(void);     /* tracks that exist on this disc (the title theme always when the music runs) */
int audio_music_track(void);           /* index of the playing track: 0 TITLE THEME, 1 UNDER COVER OF NIGHT */
const char *audio_music_track_name(int track);   /* NULL for an index past the list */
/* Tracks the cycle skips while their bit is set (bit = track index). AUDIO_TRACK_H2_THEME starts hidden: DREAMCAST MAGIC shows it once the Halo 2 Chief is found. */
#define AUDIO_TRACK_H2_THEME 5
void audio_music_hide(unsigned mask);
int audio_music_cycle(void);           /* next track on the same stream (no stop, no restart; the AICA buffer's last 0.37 s still plays out); the new index, -1 when there is no other track */

typedef struct {
    uint32_t max_gap_ms, late_polls, dry_polls, ring_misses, reads, unaligned_reads, gulps, max_gulp_ms, half_ms;
} audio_music_stats_t;
void audio_music_stats_reset(const char *label);   /* label of the serial lines ("GALLERY music underrun: ..."), counters to 0 */
void audio_music_stats(audio_music_stats_t *out);
size_t audio_music_stats_line(char *out, size_t size);   /* the VERBOSE row */

#endif

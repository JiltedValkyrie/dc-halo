#ifndef DCE_AUDIO_H
#define DCE_AUDIO_H
#include <stddef.h>
#include <stdint.h>
#include "menu.h"

void audio_init(void);
size_t audio_release_buffers(void);   /* frees the 64 KB fill buffer unless a live stream reads it; the bytes freed (menu_buffers.h, release_menu_buffers in level.c) */
void audio_shutdown(void);   /* stops the music and the sound stream so another user of the AICA stream (the opening cutscene) can run; audio_init() again afterwards */
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
void audio_music_release(void);   /* CD-R discs: audio_shutdown, but the menu sounds stay loaded (DISCOGRAPHY's fight copies play on the dialogue streams); audio_shutdown + audio_init afterwards */
#endif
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
/* The track names of the one stream (src/audio.c tracks[]): the viewer's songs and the title theme. AUDIO_TRACK_H2_THEME is above. */
#define AUDIO_TRACK_TITLE 0
#define AUDIO_TRACK_NIGHT 1
#define AUDIO_TRACK_OPENING 2
#define AUDIO_TRACK_LONG 3
#define AUDIO_TRACK_ENDING 4
int audio_music_select(int track);     /* the wanted track on the same stream (no stop, no restart), the title theme when it is missing or hidden; the playing index, -1 when there is no music, the player holds the stream, or the file will not open. Already playing: nothing happens. Menu level only (a CD read); OUTPOST pages call it with src/outpost_music.h */
int audio_music_cycle(void);           /* next track on the same stream (no stop, no restart; the AICA buffer's last 0.37 s still plays out); the new index, -1 when there is no other track */

/* ---- the DISCOGRAPHY player (src/discog_player.h; menu level only: it takes the title music's stream and gives it back) ---- */
int audio_player_probe(const char *path, uint32_t *length_ms);   /* 0: a playable DCM file (its length in ms), else -1 */
int audio_player_open(const char *path, int once, int paused);   /* the track from its start on the one stream (no second stream); paused: loaded and held at 0:00. 0 ok, -1 failed (the stream is left as it was) */
void audio_player_set_once(int once);   /* 1: play to the end and then silence (the host reads audio_player_ended); 0: loop the file (LOOP 1) */
void audio_player_pause(int paused);    /* the stream stops and the position is kept; resuming continues from the same byte */
uint32_t audio_player_time_ms(void);    /* the position being heard (the stream's clock minus what the AICA buffer still holds: good to about 0.2 s) */
uint32_t audio_player_length_ms(void);
int audio_player_ended(void);           /* a once track reached its end */
void audio_player_close(void);          /* the title theme again (from its start) */

typedef struct {
    uint32_t max_gap_ms, late_polls, dry_polls, ring_misses, reads, unaligned_reads, gulps, max_gulp_ms, half_ms;
} audio_music_stats_t;
void audio_music_stats_reset(const char *label);   /* label of the serial lines ("GALLERY music underrun: ..."), counters to 0 */
void audio_music_stats(audio_music_stats_t *out);
size_t audio_music_stats_line(char *out, size_t size);   /* the VERBOSE row */

#endif

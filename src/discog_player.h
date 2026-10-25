/* The DISCOGRAPHY music player's state machine (src/discography.h): which track, paused or playing, the loop mode, next / back, PLAY ALL. Portable (no KOS), host
 * tested by tests/discog_player_test.c. DEPARTURE, not OpenCE. It decides; main.c does: each frame the host applies `serial` / `paused` / discog_once to the audio
 * stream (audio.c audio_player_*) and reports the position back with discog_player_tick.
 *
 * Sequence: PLAY ALL walks every present track of every album in table order; an album's track walks that album only. LOOP OFF (the default) stops at the end of the
 * sequence (the last track waits paused at 0:00); LOOP 1 repeats the track; LOOP ALL repeats the sequence. BACK restarts the track when it has played more than 3 s, else
 * goes to the one before (the first track of the sequence restarts; LOOP ALL wraps to the last). NEXT at the end of the sequence wraps only under LOOP ALL. */
#ifndef DCE_DISCOG_PLAYER_H
#define DCE_DISCOG_PLAYER_H

#include <stdint.h>
#include <stdio.h>
#include "discography.h"

enum { DP_LOOP_OFF, DP_LOOP_ONE, DP_LOOP_ALL };
#define DP_BACK_RESTART_MS 3000u

typedef struct {
    int active;        /* a track is chosen (the player page is, or was, open); 0: nothing for the host to play */
    int flat;          /* the current track (discography.h flat number) */
    int scope;         /* -1: PLAY ALL, every album; else the album whose tracks the sequence walks */
    int paused;
    int loop;          /* DP_LOOP_* */
    uint32_t serial;   /* bumped whenever the host must open `flat` from its start (and pause it when `paused`) */
    uint32_t pos_ms, len_ms;   /* reported by the host */
} discog_player_t;

static inline void discog_player_init(discog_player_t *p) {
    p->active = 0; p->flat = 0; p->scope = -1; p->paused = 0; p->loop = DP_LOOP_OFF; p->serial = 0; p->pos_ms = p->len_ms = 0;
}

/* 1 when the host must loop the file on its own (LOOP 1); else it plays once and reports the end through discog_player_tick. */
static inline int discog_looping_one(const discog_player_t *p) { return p->loop == DP_LOOP_ONE; }

/* the flat range [lo, hi) of the sequence */
static inline void dp_range(const discog_player_t *p, int *lo, int *hi) {
    if (p->scope < 0 || p->scope >= DISCOG_ALBUMS) { *lo = 0; *hi = discog_total(); return; }
    *lo = discog_flat(p->scope, 0);
    *hi = *lo + discog_albums[p->scope].count;
}
/* the nearest present track from `from` in direction dir (+1 / -1) inside [lo, hi), -1 none; from itself is not looked at */
static inline int dp_step(const uint8_t *present, int from, int dir, int lo, int hi) {
    for (int f = from + dir; f >= lo && f < hi; f += dir) if (present[f]) return f;
    return -1;
}
static inline int dp_first(const uint8_t *present, int lo, int hi) { return lo < hi && present[lo] ? lo : dp_step(present, lo, +1, lo, hi); }
static inline int dp_last(const uint8_t *present, int lo, int hi) { return hi > lo && present[hi - 1] ? hi - 1 : dp_step(present, hi - 1, -1, lo, hi); }

static inline void dp_open(discog_player_t *p, int flat, int paused) {
    p->active = 1; p->flat = flat; p->paused = paused; p->pos_ms = 0; p->serial++;
}

/* Starts a track from its first second; scope -1 is PLAY ALL. 0 ok, -1 when that track is not present. */
static inline int discog_play(discog_player_t *p, const uint8_t *present, int scope, int flat) {
    if (flat < 0 || flat >= discog_total() || !present[flat]) return -1;
    p->scope = scope;
    dp_open(p, flat, 0);
    return 0;
}
/* PLAY ALL: the first present track of the first album that has one. -1 when nothing is present. */
static inline int discog_play_all(discog_player_t *p, const uint8_t *present) {
    const int first = dp_first(present, 0, discog_total());
    return first < 0 ? -1 : discog_play(p, present, -1, first);
}
static inline void discog_stop(discog_player_t *p) { p->active = 0; p->paused = 0; p->pos_ms = 0; }
static inline void discog_toggle_pause(discog_player_t *p) { if (p->active) p->paused = !p->paused; }
static inline void discog_loop_one(discog_player_t *p) { p->loop = p->loop == DP_LOOP_ONE ? DP_LOOP_OFF : DP_LOOP_ONE; }
static inline void discog_loop_all(discog_player_t *p) { p->loop = p->loop == DP_LOOP_ALL ? DP_LOOP_OFF : DP_LOOP_ALL; }

/* NEXT: the next present track of the sequence; at the end, the first under LOOP ALL, else nothing changes (-1). A paused player stays paused on the new track. */
static inline int discog_next(discog_player_t *p, const uint8_t *present) {
    if (!p->active) return -1;
    int lo, hi;
    dp_range(p, &lo, &hi);
    int to = dp_step(present, p->flat, +1, lo, hi);
    if (to < 0 && p->loop == DP_LOOP_ALL) to = dp_first(present, lo, hi);
    if (to < 0) return -1;
    dp_open(p, to, p->paused);
    return to;
}
/* BACK: past 3 s the same track from the start, else the track before (the first one restarts; LOOP ALL wraps to the last). */
static inline int discog_back(discog_player_t *p, const uint8_t *present) {
    if (!p->active) return -1;
    int lo, hi;
    dp_range(p, &lo, &hi);
    int to = p->flat;
    if (p->pos_ms <= DP_BACK_RESTART_MS) {
        const int before = dp_step(present, p->flat, -1, lo, hi);
        if (before >= 0) to = before;
        else if (p->loop == DP_LOOP_ALL) { const int last = dp_last(present, lo, hi); if (last >= 0) to = last; }
    }
    dp_open(p, to, p->paused);
    return to;
}

/* The host's frame report: the position and length of the playing track and whether it reached its end (the host plays once unless discog_looping_one). */
static inline void discog_player_tick(discog_player_t *p, const uint8_t *present, uint32_t pos_ms, uint32_t len_ms, int ended) {
    if (!p->active) return;
    p->pos_ms = pos_ms;
    p->len_ms = len_ms;
    if (!ended || p->paused) return;
    if (p->loop == DP_LOOP_ONE) { dp_open(p, p->flat, 0); return; }   /* the host loops by itself; a stream that ended anyway restarts */
    if (discog_next(p, present) >= 0) return;
    dp_open(p, p->flat, 1);   /* the end of the sequence under LOOP OFF: the last track waits at 0:00 */
}

/* The DISCOGRAPHY page's rows: PLAY ALL (-1) when any track is present, then every album that has a present track (its album number). Returns the row count. */
static inline int dp_list_rows(const uint8_t *present, int *rows) {
    int n = 0, any = 0, album_rows[DISCOG_ALBUMS], albums = 0;
    for (int a = 0; a < DISCOG_ALBUMS; a++) {
        int has = 0;
        for (int t = 0; t < discog_albums[a].count; t++) has |= present[discog_flat(a, t)] != 0;
        any |= has;
        if (has) album_rows[albums++] = a;
    }
    if (any) rows[n++] = -1;
    for (int i = 0; i < albums; i++) rows[n++] = album_rows[i];
    return n;
}
/* The present tracks of an album, as flat numbers. Returns how many. */
static inline int dp_album_rows(const uint8_t *present, int album, int *flats) {
    int n = 0;
    if (album < 0 || album >= DISCOG_ALBUMS) return 0;
    for (int t = 0; t < discog_albums[album].count; t++) if (present[discog_flat(album, t)]) flats[n++] = discog_flat(album, t);
    return n;
}

/* "M:SS" */
static inline void discog_time_text(uint32_t ms, char *out, size_t size) {
    const uint32_t s = ms / 1000u;
    snprintf(out, size, "%u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60u));
}

#endif

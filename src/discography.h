/* DISCOGRAPHY (main menu extra): the albums and tracks, ONE table (add a track or an album here and nowhere else), the (arena, wave) -> track table of FIREFIGHT,
 * and the campaign tags of the arena copies. Portable (no KOS), host tested by tests/discography_test.c.
 * DEPARTURE, not OpenCE: OpenCE has no music player. The HALO album is the whole pieces of Halo's music the port already ships on the disc (the title theme, the
 * cutscene and travel pieces that are one tag each, the credits); OpenCE's other music tags are loop layers the scripts mix, not songs, so they are not tracks.
 * File names are the disc root files (menu music: tools/extract-menu-audio.py, extract-gallery-music.py, export_credits_audio.py; DC EVOLVED:
 * tools/import-discography.py). A track whose file is not on the disc is left out of every list (audio.c audio_player_probe). */
#ifndef DCE_DISCOGRAPHY_H
#define DCE_DISCOGRAPHY_H

#include <stdint.h>

typedef struct {
    const char *title;       /* exact spelling: shown as is */
    const char *subtitle;    /* a second line under the title, or "" */
    const char *artist;
    const char *path;        /* "/cd/<file>": a DCM file (musicstream.h) */
    uint32_t campaign_tag;   /* the tag of its arena copy in the host map's dialogue index (dialogue_music_start), 0: no arena copy */
    uint32_t unlock;         /* 0: always listed; else a menu.unlocks bit the track needs (a locked track is not listed at all: no row, no placeholder) */
} discog_track_t;

typedef struct {
    const char *name, *artist;
    const discog_track_t *tracks;
    int count;
} discog_album_t;

#define DISCOG_ALBUMS 2
#define DISCOG_MAX_TRACKS 16   /* the flat list of every track of every album; the table asserts it */

/* Flat track numbers (album by album, in table order): the order of the arrays below. */
enum {
    DISCOG_T_TITLE, DISCOG_T_OPENING, DISCOG_T_NIGHT, DISCOG_T_MAW, DISCOG_T_ENDING, DISCOG_T_CREDITS, DISCOG_T_H2_THEME,   /* HALO */
    DISCOG_T_SVET, DISCOG_T_NO_GOD, DISCOG_T_ANNIH8TION,                                                 /* DC EVOLVED */
    DISCOG_TRACKS
};
_Static_assert(DISCOG_TRACKS <= DISCOG_MAX_TRACKS, "DISCOG_MAX_TRACKS");

/* The arena copies: the loop rows of the host map dialogue index (tools/assets/discography_pack.py; the index needs tags below 65536, these are far above any map tag number). */
#define DISCOG_TAG_SVET 0xFFF1u
#define DISCOG_TAG_NO_GOD 0xFFF2u
#define DISCOG_TAG_ANNIH8TION 0xFFF3u
/* The unlock bit of the Halo 2 theme: menu.h MENU_UNLOCK_H2_CHIEF (main.c asserts they are the same). */
#define DISCOG_UNLOCK_H2_CHIEF 1u

static const discog_track_t discog_halo_tracks[] = {
    { "TITLE THEME", "", "Marty O'Donnell", "/cd/music.dat", 0, 0 },
    { "PILLAR OF AUTUMN OPENING", "", "Marty O'Donnell", "/cd/gallery_opening.dcm", 0, 0 },
    { "UNDER COVER OF NIGHT", "", "Marty O'Donnell", "/cd/gallery_night.dcm", 0, 0 },
    { "THE MAW: LONG ENCOUNTER", "", "Marty O'Donnell", "/cd/gallery_long.dcm", 0, 0 },
    { "ENDING", "", "Marty O'Donnell", "/cd/gallery_ending.dcm", 0, 0 },
    { "CREDITS", "", "Marty O'Donnell", "/cd/credits.dcm", 0, 0 },
    { "HALO 2 THEME", "", "", "/cd/gallery_h2theme.dcm", 0, DISCOG_UNLOCK_H2_CHIEF },   /* the viewer's file (tools/extract-h2-music.py): one copy on the disc */
};
static const discog_track_t discog_evolved_tracks[] = {
    { "Svet Sinteze", "", "Jilted Valkyrie", "/cd/dce_svet_sinteze.dcm", DISCOG_TAG_SVET, 0 },
    { "No God Amongst Men", "", "X@GrimfelOfficial", "/cd/dce_no_god_amongst_men.dcm", DISCOG_TAG_NO_GOD, 0 },
    { "AnniH8tion", "(Terminus Arena Song)", "X@GrimfelOfficial", "/cd/dce_annih8tion.dcm", DISCOG_TAG_ANNIH8TION, 0 },
};
static const discog_album_t discog_albums[DISCOG_ALBUMS] = {
    { "HALO", "Marty O'Donnell", discog_halo_tracks, (int)(sizeof(discog_halo_tracks) / sizeof(discog_halo_tracks[0])) },
    { "DC EVOLVED", "", discog_evolved_tracks, (int)(sizeof(discog_evolved_tracks) / sizeof(discog_evolved_tracks[0])) },
};

static inline int discog_total(void) {
    int n = 0;
    for (int a = 0; a < DISCOG_ALBUMS; a++) n += discog_albums[a].count;
    return n;
}
/* flat number of (album, track), -1 out of range */
static inline int discog_flat(int album, int track) {
    if (album < 0 || album >= DISCOG_ALBUMS || track < 0 || track >= discog_albums[album].count) return -1;
    int n = 0;
    for (int a = 0; a < album; a++) n += discog_albums[a].count;
    return n + track;
}
/* (album, track) of a flat number; 0 and the album / track in the out pointers, -1 out of range */
static inline int discog_unflat(int flat, int *album, int *track) {
    if (flat < 0) return -1;
    for (int a = 0; a < DISCOG_ALBUMS; a++) {
        if (flat < discog_albums[a].count) { *album = a; *track = flat; return 0; }
        flat -= discog_albums[a].count;
    }
    return -1;
}
static inline const discog_track_t *discog_track(int flat) {
    int a, t;
    return discog_unflat(flat, &a, &t) ? 0 : &discog_albums[a].tracks[t];
}
/* The artist line of a track: its own, or the album's. */
static inline const char *discog_artist(int flat) {
    int a, t;
    if (discog_unflat(flat, &a, &t)) return "";
    return discog_albums[a].tracks[t].artist[0] ? discog_albums[a].tracks[t].artist : discog_albums[a].artist;
}

/* ---- FIREFIGHT's music: (arena, wave) -> flat track. Waves are 1 based; a wave past the table's last entry keeps the last one (the endless waves). ---- */
enum { DISCOG_ARENA_PURGATORY, DISCOG_ARENA_TERMINUS, DISCOG_ARENAS };
#define DISCOG_ARENA_WAVES 10
static const uint8_t discog_arena_table[DISCOG_ARENAS][DISCOG_ARENA_WAVES] = {
    { DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET, DISCOG_T_SVET },
    { DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION,
      DISCOG_T_ANNIH8TION, DISCOG_T_ANNIH8TION, DISCOG_T_NO_GOD },
};
/* -1 for an arena that does not exist. Wave 0 or less counts as wave 1. */
static inline int discog_arena_track(int arena, int wave) {
    if (arena < 0 || arena >= DISCOG_ARENAS) return -1;
    if (wave < 1) wave = 1;
    if (wave > DISCOG_ARENA_WAVES) wave = DISCOG_ARENA_WAVES;
    return discog_arena_table[arena][wave - 1];
}
/* 1 when the track may be listed with these menu.unlocks: it needs no unlock, or the player has it. */
static inline int discog_unlocked(int flat, int unlocks) {
    const discog_track_t *t = discog_track(flat);
    return t && (!t->unlock || (unlocks & (int)t->unlock) != 0);
}
/* The tag of a track's arena copy (dialogue_music_start), 0 when the track has none. */
static inline uint32_t discog_campaign_tag(int flat) {
    const discog_track_t *t = discog_track(flat);
    return t ? t->campaign_tag : 0u;
}

#endif

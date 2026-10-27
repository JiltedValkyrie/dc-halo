/* DISCOGRAPHY (main menu extra): the albums and tracks, ONE table (add a track or an album here and nowhere else), FIREFIGHT's (side, arena, wave) -> fight music rule,
 * and the tags of the fight copies. Portable (no KOS), host tested by tests/discography_test.c.
 * DEPARTURE, not OpenCE: OpenCE has no music player. The HALO album is the whole pieces of Halo's music the port already ships on the disc (the title theme, the
 * cutscene and travel pieces that are one tag each, the credits); OpenCE's other music tags are loop layers the scripts mix, not songs, so they are not tracks.
 * File names are the disc root files (menu music: tools/extract-menu-audio.py, extract-gallery-music.py, export_credits_audio.py; DC EVOLVED:
 * tools/import-discography.py; OUTPOST, her own songs: tools/assets/outpost_music.py). A track whose file is not on the disc is left out of every list (audio.c audio_player_probe). */
#ifndef DCE_DISCOGRAPHY_H
#define DCE_DISCOGRAPHY_H

#include <stdint.h>

typedef struct {
    const char *title;       /* exact spelling: shown as is */
    const char *subtitle;    /* a second line under the title, or "" */
    const char *artist;
    const char *path;        /* "/cd/<file>": a DCM file (musicstream.h) */
    uint32_t campaign_tag;   /* the loop tag of its fight copy in /cd/ffmusic's dialogue index (dialogue_music_start), 0: none */
    uint32_t unlock;         /* 0: always listed; else a menu.unlocks bit the track needs (a locked track is not listed at all: no row, no placeholder) */
} discog_track_t;

typedef struct {
    const char *name, *artist;
    const discog_track_t *tracks;
    int count;
} discog_album_t;

#define DISCOG_ALBUMS 3
#define DISCOG_MAX_TRACKS 16   /* the flat list of every track of every album; the table asserts it */

/* Flat track numbers (album by album, in table order): the order of the arrays below. */
enum {
    DISCOG_T_TITLE, DISCOG_T_OPENING, DISCOG_T_NIGHT, DISCOG_T_MAW, DISCOG_T_ENDING, DISCOG_T_CREDITS, DISCOG_T_H2_THEME,   /* HALO */
    DISCOG_T_NO_GOD,                                                                                     /* DC EVOLVED */
    DISCOG_T_ROOM, DISCOG_T_HOLD, DISCOG_T_WELD, DISCOG_T_WATCH,                                         /* OUTPOST */
    DISCOG_TRACKS
};
_Static_assert(DISCOG_TRACKS <= DISCOG_MAX_TRACKS, "DISCOG_MAX_TRACKS");

/* The fight copies: the loop rows of FIREFIGHT's own music index, /cd/ffmusic/dialogue_index.bin (tools/assets/outpost_music.py; the index needs tags below 65536, these are far
 * above any map tag number). 0xFFF1 and 0xFFF3 were Svet Sinteze and AnniH8tion (retired 2026-10-27, her ruling): never reuse them. */
#define DISCOG_TAG_NO_GOD 0xFFF2u
#define DISCOG_TAG_COVENANT 0xFFF4u     /* HOLD THE DOOR, looped */
#define DISCOG_TAG_FLOOD 0xFFF5u        /* THE WELD GIVES WAY, looped */
#define DISCOG_TAG_QUARANTINE 0xFFF6u   /* the playlist: HOLD THE DOOR, THE WELD GIVES WAY, in turn, no gap (dialogue.c LOOP_PLAYLIST); no track of its own */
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
    { "No God Amongst Men", "", "X@GrimfelOfficial", "/cd/dce_no_god_amongst_men.dcm", DISCOG_TAG_NO_GOD, 0 },
};
/* OUTPOST: her own four songs (22050 Hz stereo DCM2; the story reader plays A ROOM WITH A DOOR and THE LONG WATCH from the same files, src/outpost_reader_music.h). The album's
 * artist is her name, as the other albums' are; each track's second line is her credit as she gives it (the card wraps a long artist line between words, the list row does not). */
#define DISCOG_OUTPOST_CREDIT "Copyright (c) 2026 Jilted Valkyrie"
static const discog_track_t discog_outpost_tracks[] = {
    { "A ROOM WITH A DOOR", DISCOG_OUTPOST_CREDIT, "", "/cd/dce_outpost_opening.dcm", 0, 0 },
    { "HOLD THE DOOR", DISCOG_OUTPOST_CREDIT, "", "/cd/dce_outpost_covenant.dcm", DISCOG_TAG_COVENANT, 0 },
    { "THE WELD GIVES WAY", DISCOG_OUTPOST_CREDIT, "", "/cd/dce_outpost_flood.dcm", DISCOG_TAG_FLOOD, 0 },
    { "THE LONG WATCH", DISCOG_OUTPOST_CREDIT, "", "/cd/dce_outpost_endtheme.dcm", 0, 0 },
};
static const discog_album_t discog_albums[DISCOG_ALBUMS] = {
    { "HALO", "Marty O'Donnell", discog_halo_tracks, (int)(sizeof(discog_halo_tracks) / sizeof(discog_halo_tracks[0])) },
    { "DC EVOLVED", "", discog_evolved_tracks, (int)(sizeof(discog_evolved_tracks) / sizeof(discog_evolved_tracks[0])) },
    { "OUTPOST", "Jilted Valkyrie", discog_outpost_tracks, (int)(sizeof(discog_outpost_tracks) / sizeof(discog_outpost_tracks[0])) },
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

/* ---- FIREFIGHT's music (her ruling 2026-10-27; free play, contracts and the SHOOTING RANGE alike): the side's song, looped for the whole run, never restarted by a wave:
 *   COVENANT -> HOLD THE DOOR, FLOOD -> THE WELD GIVES WAY, QUARANTINE (the mix) -> the two in turn with no gap (DISCOG_TAG_QUARANTINE).
 *   TERMINUS (the arena, and a real-level arena with TERMINUS's rules) -> No God Amongst Men from wave DISCOG_NO_GOD_WAVE on (8, 9, 10 and the endless waves), whatever the side.
 * The sides are firefight_waves.h FF_SIDE_* in this order (tests/discography_test.c pins it); arena: 1 TERMINUS, 0 any other. ---- */
enum { DISCOG_SIDE_FLOOD, DISCOG_SIDE_COVENANT, DISCOG_SIDE_QUARANTINE, DISCOG_SIDES };
#define DISCOG_NO_GOD_WAVE 8
/* The loop tag (dialogue_music_start) of a run's music now; 0 for a side that does not exist. Wave 0 or less (the pre-wave) counts as wave 1. */
static inline uint32_t discog_fight_tag(int side, int terminus, int wave) {
    static const uint32_t by_side[DISCOG_SIDES] = { DISCOG_TAG_FLOOD, DISCOG_TAG_COVENANT, DISCOG_TAG_QUARANTINE };
    if (side < 0 || side >= DISCOG_SIDES) return 0u;
    if (terminus && wave >= DISCOG_NO_GOD_WAVE) return DISCOG_TAG_NO_GOD;
    return by_side[side];
}
/* 1 when the track may be listed with these menu.unlocks: it needs no unlock, or the player has it. */
static inline int discog_unlocked(int flat, int unlocks) {
    const discog_track_t *t = discog_track(flat);
    return t && (!t->unlock || (unlocks & (int)t->unlock) != 0);
}
/* The loop tag of a track's fight copy (dialogue_music_start), 0 when the track has none. */
static inline uint32_t discog_campaign_tag(int flat) {
    const discog_track_t *t = discog_track(flat);
    return t ? t->campaign_tag : 0u;
}

#endif

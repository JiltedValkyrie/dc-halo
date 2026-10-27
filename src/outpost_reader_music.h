/* OUTPOST story reader music: the song of each document (src/outpost_docs.h: 0 the opening, 1..27 the contract reports, 28 THE CONTRACTS, 29 THE LONG WATCH, 30 THE DEEPER DEBRIS).
 *
 * Halo: DCE DEPARTURE, not OpenCE (OpenCE has no OUTPOST and no story after the campaign). Her ruling 2026-10-27: the Halo 2 theme by default, a more somber page plays her A ROOM
 * WITH A DOOR or a Halo song that fits the mood; the opening plays A ROOM WITH A DOOR and the ending THE LONG WATCH. The moods of the table were read from the documents' text
 * (the diary page weighted most), one row a document; a row is the whole change to retune it. tests/test_outpost_reader_music.py pins it against outpost_docs.h.
 *
 * Every song is a DCM file in the disc root played on the title music's one stream (audio.c audio_player_open). Each sits on the disc(s) tools/stage_discs.py ROOT_ONE_DISC says
 * (A ROOM WITH A DOOR and THE LONG WATCH on both discs, UNDER COVER OF NIGHT disc 1 only, the Halo 2 theme, THE MAW and ENDING disc 2 only). A page whose song is not on the
 * inserted disc plays the Halo 2 theme instead, and without that the page's own menu song plays on (outpost_intro_play.c orm_open): no page waits for the other disc.
 * Portable (no KOS): a table and three lookups. */
#ifndef DCE_OUTPOST_READER_MUSIC_H
#define DCE_OUTPOST_READER_MUSIC_H

#include <stdint.h>

enum { ORM_H2THEME, ORM_ROOM, ORM_NIGHT, ORM_LONG, ORM_ENDING, ORM_WATCH, ORM_SONGS };
static const char *const orm_paths[ORM_SONGS] = {
    "/cd/gallery_h2theme.dcm",       /* HALO 2 THEME (tools/extract-h2-music.py): the reader's default, outpost_intro.h OI_MUSIC_PATH */
    "/cd/dce_outpost_opening.dcm",   /* A ROOM WITH A DOOR (her song, tools/assets/outpost_music.py) */
    "/cd/gallery_night.dcm",         /* UNDER COVER OF NIGHT */
    "/cd/gallery_long.dcm",          /* THE MAW: LONG ENCOUNTER */
    "/cd/gallery_ending.dcm",        /* ENDING */
    "/cd/dce_outpost_endtheme.dcm",  /* THE LONG WATCH (her song) */
};

#define ORM_DOCS 31   /* outpost_docs.h: documents 0 .. 30 */
static const uint8_t orm_table[ORM_DOCS] = {
    ORM_ROOM,       /*  0 OPENING: her opening theme */
    ORM_H2THEME,    /*  1 MESS HALL: wistful, wry */
    ORM_H2THEME,    /*  2 LIFEBOAT BAY: hopeful, nervous */
    ORM_ROOM,       /*  3 CRASH SITE: somber, a grave keeps its own lights */
    ORM_ROOM,       /*  4 THE CLIFFSIDE: somber, old trauma */
    ORM_ROOM,       /*  5 THE RUBBLE: tender, "I built a room today. It has a door." */
    ORM_H2THEME,    /*  6 WAR GAMES 1: brisk, training */
    ORM_H2THEME,    /*  7 GRAV LIFT FIELD: adventurous, comic */
    ORM_NIGHT,      /*  8 SHUTTLE BAY: loud, then dread on the Truth and Reconciliation */
    ORM_H2THEME,    /*  9 LANDFALL */
    ORM_H2THEME,    /* 10 HIGH GROUND */
    ORM_H2THEME,    /* 11 SECURITY CENTRE */
    ORM_H2THEME,    /* 12 BRIDGE CANYON */
    ORM_H2THEME,    /* 13 CONTROL ROOM APPROACH */
    ORM_H2THEME,    /* 14 WAR GAMES 2 */
    ORM_H2THEME,    /* 15 THE SWAMP */
    ORM_H2THEME,    /* 16 FACILITY YARD */
    ORM_H2THEME,    /* 17 THE STACKS */
    ORM_H2THEME,    /* 18 INDEX VAULT */
    ORM_H2THEME,    /* 19 WAR GAMES 3 */
    ORM_H2THEME,    /* 20 ICEFALL */
    ORM_H2THEME,    /* 21 WHITEOUT */
    ORM_H2THEME,    /* 22 THE GENERATOR */
    ORM_H2THEME,    /* 23 FLOODED BAY */
    ORM_ROOM,       /* 24 THE CONTROL DECK: grief, where Keyes died */
    ORM_H2THEME,    /* 25 WAR GAMES 4 */
    ORM_LONG,       /* 26 ENGINE ROOM: the Maw, a war grave */
    ORM_ENDING,     /* 27 THE LAST RUN: grief and catharsis, the hangar the Longsword left from */
    ORM_H2THEME,    /* 28 THE CONTRACTS: purposeful, the call to duty */
    ORM_WATCH,      /* 29 THE LONG WATCH: her end theme */
    ORM_NIGHT,      /* 30 THE DEEPER DEBRIS: dread, "doors do not last forever" */
};

/* the song of a document; past the table: the Halo 2 theme */
static inline int orm_song(unsigned doc) { return doc < ORM_DOCS ? orm_table[doc] : ORM_H2THEME; }
static inline const char *orm_path(int song) { return song >= 0 && song < ORM_SONGS ? orm_paths[song] : orm_paths[ORM_H2THEME]; }
/* 1: the song plays once and then silence (THE LONG WATCH ends the story); 0: it loops while the page is open (every other reader page). */
static inline int orm_once(int song) { return song == ORM_WATCH; }

#endif

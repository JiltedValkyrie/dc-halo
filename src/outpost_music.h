/* OUTPOST menu music: which of the tracks the disc already has plays behind each OUTPOST page (docs/archive/outpost/OUTPOST.md section 9, her "use whatever music you need to").
 *
 * Halo: DCE DEPARTURE, not OpenCE (OpenCE has no OUTPOST menu). Nothing is composed, imported or invented: the five tracks are the ones on the title music's stream today
 * (src/audio.c tracks[]: the title theme and the viewer's songs), no new disc file, no new RAM (the menu stream is the same one). The mission's own songs are the arena
 * discography, untouched. A track the disc does not carry falls back to the title theme (music_track_pick), so a disc without the viewer's songs hears the title theme on every page.
 *
 * Use (d2's menu code, one line where the page changes): audio_music_select(outpost_music_track(page));  and OM_NONE when the menu leaves OUTPOST (back to the title theme).
 * The same track on neighbouring pages is not restarted (audio_music_select does nothing when it is already playing); a real switch is a short CD read at menu level.
 * One row a page: change a row to retune, tests/test_outpost_music.py pins the table against the track list. */
#ifndef OUTPOST_MUSIC_H
#define OUTPOST_MUSIC_H

/* the pages of the OUTPOST layer (d2's screens; docs/archive/outpost/OUTPOST.md 5), OM_NONE = outside OUTPOST */
enum { OM_NONE, OM_HUB, OM_MISSIONS, OM_CONTRACT, OM_DEBRIEF, OM_ROSTER, OM_CARD, OM_PROFILE, OM_TALK, OM_CODEX, OM_BASE, OM_ARMOUR_UP, OM_REWARD, OM_PAGES };

/* the track indices of src/audio.c tracks[] (audio.h AUDIO_TRACK_*); duplicated here so this header stays free of the menu and KOS headers, and pinned by the test */
enum { OM_TRACK_TITLE = 0, OM_TRACK_NIGHT = 1, OM_TRACK_OPENING = 2, OM_TRACK_LONG = 3, OM_TRACK_ENDING = 4 };

static const unsigned char outpost_music_table[OM_PAGES] = {
    [OM_NONE]     = OM_TRACK_TITLE,     /* the main menu and everything outside OUTPOST: the title theme, as before */
    [OM_HUB]      = OM_TRACK_TITLE,     /* the platform: the title theme, the game's own voice */
    [OM_MISSIONS] = OM_TRACK_TITLE,     /* today's FIREFIGHT page: unchanged */
    [OM_CONTRACT] = OM_TRACK_TITLE,     /* the briefing's three lines are read over the title theme */
    [OM_DEBRIEF]  = OM_TRACK_TITLE,
    [OM_ROSTER]   = OM_TRACK_NIGHT,     /* the people: the quiet song of the night camp (UNDER COVER OF NIGHT) */
    [OM_CARD]     = OM_TRACK_NIGHT,
    [OM_PROFILE]  = OM_TRACK_NIGHT,
    [OM_TALK]     = OM_TRACK_NIGHT,
    [OM_CODEX]    = OM_TRACK_NIGHT,
    [OM_BASE]     = OM_TRACK_TITLE,     /* the workshop: back to the title theme */
    [OM_ARMOUR_UP] = OM_TRACK_OPENING,  /* a step up: the opening's fanfare (PILLAR OF AUTUMN OPENING) */
    [OM_REWARD]   = OM_TRACK_ENDING,    /* the TERMINUS clear: ENDING */
};

/* the wanted track of a page (audio_music_select falls back to the title theme when the disc lacks it); a page past the table is outside OUTPOST */
static inline int outpost_music_track(int page) {
    return page > 0 && page < OM_PAGES ? outpost_music_table[page] : OM_TRACK_TITLE;
}

#endif

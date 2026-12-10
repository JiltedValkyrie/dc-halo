#ifndef RAM_FLOOR_H
#define RAM_FLOOR_H
/* The gameplay RAM floor: the heap a map keeps free after its load; nothing loaded later (a language table, the pause font, a far mesh, an aimed-at
 * detail mesh) takes it below. Decision 2026-12-10: a multiplayer match keeps 1 MB; the campaign, FIREFIGHT and OUTPOST keep 2 MB.
 * The campaign ELF reads the constant (its code is unchanged). The MP ELF reads ram_floor_match, which level.c sets with mp_mode at the match start and
 * clears at its end, so the MP ELF's menus and its FIREFIGHT keep 2 MB. Defined in lang.c (linked in both ELFs). */
#define RAM_FLOOR_CAMPAIGN (2048u * 1024u)
#define RAM_FLOOR_MATCH (1024u * 1024u)
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
extern unsigned char ram_floor_match;
#define RAM_FLOOR (ram_floor_match ? RAM_FLOOR_MATCH : RAM_FLOOR_CAMPAIGN)
#else
#define RAM_FLOOR RAM_FLOOR_CAMPAIGN
#endif
#endif

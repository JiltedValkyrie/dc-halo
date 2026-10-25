/* FIREFIGHT's PLAYERS setting: how many players a match has (1 to 4) and where the choice is kept. Portable, no dependencies (menu.c / menu_draw.c compile on the host without SH4ZAM).
 * DEPARTURE, not OpenCE (OpenCE has no Firefight). The bots are src/firefight_allies.h's; the row is menu.c's. */
#ifndef DCE_FIREFIGHT_PLAYERS_H
#define DCE_FIREFIGHT_PLAYERS_H

#define FFA_PLAYERS_DEFAULT 2     /* you + REEF (Blue): the frame budget's choice */

/* HALOFIRE (firefight_record.h): the flags byte keeps FFR_FLAG_FPS30 in bit 0; the players are bits 1-2 (players - 1) and bit 3 marks "set" (an older file, bit 3 clear, reads as the default). */
#define FFA_FLAG_PLAYERS_SET 0x08u
static inline unsigned ffa_players_from_flags(unsigned flags) { return (flags & FFA_FLAG_PLAYERS_SET) ? 1u + ((flags >> 1) & 3u) : (unsigned)FFA_PLAYERS_DEFAULT; }
static inline unsigned ffa_flags_with_players(unsigned flags, unsigned players) {
    if (players < 1) players = 1;
    if (players > 4) players = 4;
    return (flags & ~0x0Eu) | FFA_FLAG_PLAYERS_SET | ((players - 1u) << 1);
}
/* the Chief bots of a match of `players` players: players - 1, at most 3 */
static inline unsigned ffa_bots_for(unsigned players) { return players < 1 ? 0u : players > 4 ? 3u : players - 1u; }

#endif

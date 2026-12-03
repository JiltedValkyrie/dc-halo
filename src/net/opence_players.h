/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* How many players a crossplay match may hold, in one place. OPENCE_XP_PLAYERS sizes every native roster table
 * (session settings, load ticket, unit inbox, authority, the level's per-player state); it is the MP engine's own
 * player count (mp_engine.h MP_MAX_PLAYERS), so a native player is always a game slot. What a console really joins
 * is smaller: the list's broadband cap (crossplay_limits.c max_capacity) and a modem's cap,
 * OPENCE_XP_MODEM_PLAYERS (crossplay_modem_limits.h), which also bounds the session itself on a slow line. */
#ifndef DCE_OPENCE_PLAYERS_H
#define DCE_OPENCE_PLAYERS_H
/* 16 since 2026-11-19 (her order: EXPERIMENTAL on broadband; Chupathingy's policy lets a console of the Xbox's class join 16: docs/delta/peer.md "Platform policy", pin 93e5a61c, Xbox row
 * hosts 16, joins 32 (16 on a stock build); there is no Dreamcast row, an unknown platform has no limit). Proven on a
 * console: OPENCE_XP_TESTED_PLAYERS (8 is OUR figure, what her boots proved, not a Chupathingy limit); a game with more slots than that says EXPERIMENTAL on the list and on the JOIN page until her boots prove it. */
#define OPENCE_XP_PLAYERS 16u
#define OPENCE_XP_TESTED_PLAYERS 8u
#define OPENCE_XP_MODEM_PLAYERS 2u
#endif

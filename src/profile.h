/* The player's permanent PROFILE in the game (GitHub #23 achievements, #33 skulls): src/profile_save.h is the portable rule set (files HALOPROF / HALOPRF2, generations, write lock, toasts),
 * this header names the skulls the build ships and the one global state every screen and the level share, profile_vmu.c is the card I/O. Halo: DCE DEPARTURE (addition): OpenCE has no
 * profile file, no achievements and no skulls; the campaign progress it keeps is the player profile in saved_games.c, which a Dreamcast VMU save does not replace. */
#ifndef DCE_PROFILE_H
#define DCE_PROFILE_H

/* Shipped skulls (profile_save.h PRF_SKULL_SHIPPED; Lead 2026-11-06: a skull not finished is NOT in the list): bit 0 Bandanna, 1 Grunt Birthday Party, 2 Spoils (the old Iron, renamed by Gouache 2026-11-24; both sides carry the
 * other's weapons, level.c skull_spoils_on), 3 Mythic, 4 Boom, 5 Famine, 6 Pinata. Spoils joined the mask on 2026-11-24 ruling, so Headhunter needs it too (profile_save.h). The mask is the only place that says so: the rows,
 * Headhunter and It's Thinking follow it. */
#define PRF_SKULL_SHIPPED 0x7Fu
#define PRF_EGG_SHIPPED 0u   /* Megg, Madrigal, pipe, thirsty Grunt, T-Rex: no egg behaviour is in this build, so no egg row (an egg comes back with its egg build and its hook) */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER   /* #51: Grand Tour counts the match maps of the disc (bit = map - MAP_MP_FIRST); the mask is u32 (F-MP-MAPS-U32, 32 maps at most); the campaign build keeps profile_save.h's all-ones fallback and never sets a map bit */
#include "map_mp.h"
#define PRF_MP_MAPS_ALL (MAP_MP_RETAIL_COUNT >= 32 ? 0xFFFFFFFFu : (1u << MAP_MP_RETAIL_COUNT) - 1u)   /* the retail rows only: a Map Pack map (#589) is not on every disc, so it never counts */
#endif
#include "profile_save.h"

extern prf_state_t profile;   /* the one profile of the session (zero rows until profile_boot ran) */

/* Boot, once, before the first menu frame: reads HALOPROF and HALOPRF2, the newest good file wins; no card or no file keeps the defaults (nothing is lost, the first change writes). Prints one
 * PROFILE row (files good, generation, achievements, skulls found). */
void profile_boot(void);
/* The frame hook of every loop that draws the SAVING corner: call it AFTER the frame that drew it was submitted. Writes when a write is armed and the corner was drawn (prf_frame); prints one PROFILE SAVE ms row. */
void profile_frame(void);
/* A loop that draws no SAVING frame (a load, a cutscene skip, a level exit): writes now if one is armed (prf_flush). */
void profile_flush(void);
/* Gate for the earning events: 1 when achievements may be earned now. Retail MCC: while ANY skull is ON nothing is earned (Lead 2026-11-06); a skull FIND is always allowed (prf_find has no skull gate). */
/* The final words and points (profile_vmu.c) by bit number (profile_save.h order); skull names by skull number. The text is ISO 8859-1 (the menu font's encoding). */
const char *profile_ach_name(unsigned bit);
const char *profile_ach_note(unsigned bit);
unsigned profile_ach_points(unsigned bit);
const char *profile_skull_name(unsigned skull);
/* How many rows the list shows and how many are earned: the shipped set only (PRF_SHOWN_MASK). */
static inline unsigned profile_shown_count(void) { return (unsigned)__builtin_popcount(PRF_SHOWN_MASK); }
static inline unsigned profile_earned_count(void) { return (unsigned)__builtin_popcount(profile.p.ach & PRF_SHOWN_MASK); }
/* The list pages' row to bit maps: the ACHIEVEMENTS page lists the shown rows in bit order, the SKULLS page the shipped skulls in skull order (-1 past the end). */
static inline int profile_nth_bit(uint32_t mask, unsigned n) {
    for (unsigned b = 0; b < 32u; b++) if ((mask >> b & 1u) && n-- == 0u) return (int)b;
    return -1;
}
static inline int profile_ach_at(unsigned row) { return profile_nth_bit(PRF_SHOWN_MASK, row); }
static inline int profile_skull_at(unsigned row) { return profile_nth_bit(PRF_SKULL_SHIPPED, row); }
static inline unsigned profile_skull_rows(void) { return (unsigned)__builtin_popcount(PRF_SKULL_SHIPPED); }
/* #473 HEAD START (a Headhunter reward, Gouache FINAL 2026-11-23): the SKULLS page row is usable once Headhunter is earned; ON starts every campaign level holding the Boom skull (level.c skull_head_start). */
static inline int profile_head_start_unlocked(void) { return (profile.p.ach >> PRF_A_HEADHUNTER & 1u) != 0u; }
static inline int profile_head_start_on(void) { return profile.head_start && profile_head_start_unlocked(); }
static inline int profile_may_earn(void) { return (profile.p.skulls_selected & ~(uint32_t)PRF_SKULL_COSMETIC) == 0u; }   /* only a gameplay skull ON blocks (#119) */
/* #51 the OUTPOST rows: `mask` is outpost_ach.h oach_mask(&outpost) (row bit i = ach2 row PRF_A2_OUTPOST0 + i). `in_outpost` is the OUTPOST-only allowed flag: only an OUTPOST call site passes 1 (the save writes in level.c's run end and main.c's menu write), so no other mode can earn them; a skull ON and the debug lock still stop it (prf_open). */
static inline void profile_outpost_award(uint32_t mask, int in_outpost) {
    const int allowed = in_outpost && profile_may_earn();
    for (unsigned i = 0; i < PRF_A2_OUTPOSTS; i++) if (mask >> i & 1u) prf_unlock2(&profile, allowed, PRF_A2_OUTPOST0 + i);
}

/* #51 the OUTPOST and MULTIPLAYER blocks of the ACHIEVEMENTS page (ach2 rows 0..10 and 11..21, profile_save.h): words and points by ach2 row (menu_draw.c, Gouache's final copy). The page is
 * one list: the shown campaign rows, then a header row OUTPOST and its 11 rows, then a header row MULTIPLAYER and its 11 rows. profile_page_row maps a list row to what it shows. */
const char *profile_ach2_name(unsigned row);
const char *profile_ach2_note(unsigned row);
unsigned profile_ach2_points(unsigned row);
#define PRF_PAGE_BLOCK_ROWS 11u
#define PRF_PAGE_ROWS_MAX 64   /* the list's stack items: 24 campaign + 2 x (header + 11) at most */
enum { PRF_ROW_CAMPAIGN, PRF_ROW_OUTPOST, PRF_ROW_MP, PRF_ROW_HEAD_OUTPOST, PRF_ROW_HEAD_MP };
static inline unsigned profile_page_rows(void) { return profile_shown_count() + 2u * (1u + PRF_PAGE_BLOCK_ROWS); }
/* kind = PRF_ROW_*; *index = the campaign bit or the ach2 row (0 for a header) */
static inline int profile_page_row(unsigned row, unsigned *index) {
    const unsigned shown = profile_shown_count();
    if (row < shown) { *index = (unsigned)profile_ach_at(row); return PRF_ROW_CAMPAIGN; }
    row -= shown;
    if (row == 0u) { *index = 0; return PRF_ROW_HEAD_OUTPOST; }
    if (row <= PRF_PAGE_BLOCK_ROWS) { *index = PRF_A2_OUTPOST0 + row - 1u; return PRF_ROW_OUTPOST; }
    row -= PRF_PAGE_BLOCK_ROWS + 1u;
    if (row == 0u) { *index = 0; return PRF_ROW_HEAD_MP; }
    *index = PRF_A2_MP0 + row - 1u;
    return PRF_ROW_MP;
}
static inline unsigned profile_outpost_earned(void) { return (unsigned)__builtin_popcount(profile.p.ach2 & ((1u << PRF_A2_OUTPOSTS) - 1u)); }
static inline unsigned profile_mp_earned(void) { return (unsigned)__builtin_popcount(profile.p.ach2 >> PRF_A2_MP0 & ((1u << PRF_PAGE_BLOCK_ROWS) - 1u)); }

#endif

/* The player's permanent PROFILE in the game (GitHub #23 achievements, #33 skulls): src/profile_save.h is the portable rule set (files HALOPROF / HALOPRF2, generations, write lock, toasts),
 * this header names the skulls the build ships and the one global state every screen and the level share, profile_vmu.c is the card I/O. Halo: DCE DEPARTURE (addition): OpenCE has no
 * profile file, no achievements and no skulls; the campaign progress it keeps is the player profile in saved_games.c, which a Dreamcast VMU save does not replace. */
#ifndef DCE_PROFILE_H
#define DCE_PROFILE_H

/* Shipped skulls (profile_save.h PRF_SKULL_SHIPPED; Lead 2026-11-06: a skull not finished is NOT in the list): bit 0 Bandanna, 3 Mythic, 4 Boom, 5 Famine. Grunt Birthday Party (1), Iron (2) and
 * Pinata (6) join the mask when their pickup and review are done. The mask is the only place that says so: the rows, Headhunter and It's Thinking follow it. */
#define PRF_SKULL_SHIPPED 0x39u
#define PRF_EGG_SHIPPED 0u   /* Megg, Madrigal, pipe, thirsty Grunt, T-Rex: no egg behaviour is in this build, so no egg row (an egg comes back with its egg build and its hook) */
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
static inline int profile_may_earn(void) { return profile.p.skulls_selected == 0u; }

#endif

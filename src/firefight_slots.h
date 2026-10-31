/* OUTPOST (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST.md 3.1): who sits in the match's bot slots. Slot k (k = 0..2, bot k + 1) holds a roster bot of the player's team; outpost_team.h ot_apply fills these before a run
 * and ot_clear empties them (NULL callsign = today's companion of that slot: REEF, KILN, QUILL). Weak, so the header-only users (level.c, firefight_allies.h, firefight_chat.h, the host tests) share one copy and no
 * file needs a definition. ffa_slot_id is the roster row (outpost_save.h numbering, REEF 0) and only means something while ffa_slot_callsign[k] is set; ffa_team_cap the bots the team has (-1: PLAYERS decides).
 * ffc_line_hook: the chat's line for a roster bot beyond the three companions (level.c sets it while the lines image is open); NULL = silent for them. */
#ifndef DCE_FIREFIGHT_SLOTS_H
#define DCE_FIREFIGHT_SLOTS_H

#include <stdint.h>

/* The ids a friend's imported bot (outpost_save.h OPS_ID_IMPORT0 .. +7, the Friend ID, a Halo: DCE DEPARTURE) takes in ffa_slot_id: 21..28, past the 21 roster rows. Such an id is NEVER a roster row: opr_rows[] and
 * the roster-sized chat arrays must not be indexed with it (outpost_team.h ot_slot_roster / ot_slot_import answer which kind a slot is; outpost_team.h pins the numbers to the save's). */
#define FFA_ID_IMPORT0 21
#define FFA_IMPORTS 8
static inline int ffa_id_is_import(int id) { return id >= FFA_ID_IMPORT0 && id < FFA_ID_IMPORT0 + FFA_IMPORTS; }

extern const char *ffa_slot_callsign[3];
extern const char *ffa_slot_full[3];     /* the full name, for the names she may type (NULL: the callsign only) */
extern uint32_t ffa_slot_argb[3];        /* the armour colour (0: the slot's own table colour) */
extern uint8_t ffa_slot_talk[3];         /* how often the bot speaks up, 1 (rarely) .. 4 (always first); 0: 2 */
extern int8_t ffa_slot_id[3];
extern uint8_t ffa_team_seats;       /* the team's bots + 1; 0: PLAYERS decides (an initialised weak variable crashes a MinGW host test at -O2, so the zero is the default); use ffa_team_cap_get / _set */
extern const char *(*ffc_line_hook)(int slot, int situation);
const char *ffa_slot_callsign[3] __attribute__((weak));
const char *ffa_slot_full[3] __attribute__((weak));
uint32_t ffa_slot_argb[3] __attribute__((weak));
uint8_t ffa_slot_talk[3] __attribute__((weak));
int8_t ffa_slot_id[3] __attribute__((weak));
uint8_t ffa_team_seats __attribute__((weak));
static inline int ffa_team_cap_get(void) { return (int)ffa_team_seats - 1; }
static inline void ffa_team_cap_set(int bots) { ffa_team_seats = (uint8_t)(bots + 1); }
const char *(*ffc_line_hook)(int slot, int situation) __attribute__((weak));

#endif

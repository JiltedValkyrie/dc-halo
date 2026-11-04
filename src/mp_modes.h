/* MULTIPLAYER game type state, one at a time: a match plays ONE type, so the types' states share storage (a union in the match, not three resident structs).
 * level.c puts one `mp_mode_state_t` in mp_run_t and uses the member of the match's v.mode (MP_MODE_*). Pure and portable (no KOS). Size: the largest member. */
#ifndef MP_MODES_H
#define MP_MODES_H

#include "mp_king.h"
#include "mp_ctf.h"
#include "mp_oddball.h"
#include "mp_race.h"

typedef union {
    mp_king_t king;   /* MP_MODE_KING */
    mp_ctf_t ctf;     /* MP_MODE_CTF */
    mp_oddball_t oddball;   /* MP_MODE_ODDBALL */
    mp_race_t race;   /* MP_MODE_RACE */
} mp_mode_state_t;

#endif

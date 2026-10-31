#ifndef OUTPOST_PERSONA_H
#define OUTPOST_PERSONA_H
/* OUTPOST people: the 16 interests, the five backstory choices, the voices and one row of facts per roster id (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no
 * roster, no chat; docs/archive/outpost/OUTPOST.md 3.3, 3.5 and section 8). Data only, portable C, host tested by tests/outpost_codex_test.c.
 *
 * Roster ids: 0 REEF, 1 KILN, 2 QUILL (the main companions, firefight_bots.h ffb_people[]), 3 FLINT ... 19 CINDER (the 17 other named bots, the order of the plan's
 * table in section 8), 20 the reserved reward entry CHIEF (SIM). The plan's table is the truth for skill, weapon, driving and the unlock; this copy is pinned to it by
 * tests/test_outpost_codex.py so the three owners (d2's roster file, 69's skills, the chat here) cannot drift apart.
 *
 * VOICES are the six registers the shared event lines are written in (outpost_lines, O8): a walk-in recruit's archetype picks one (RIFLEMAN steady, GUNNER loud, SNIPER quiet,
 * MEDIC gentle, DRIVER cheery, RUNNER wired), and every named bot has one. */
#include <stdint.h>

#define OPX_BOTS 21
#define OPX_SIM 20

/* the 16 interests (a bit each in the profile's u16 and in a bot's mask), docs/archive/outpost/OUTPOST.md 3.3 */
enum { OPX_I_VEHICLES, OPX_I_SNIPING, OPX_I_SHOTGUNS, OPX_I_ROCKETS, OPX_I_RUNNING, OPX_I_TURRETS, OPX_I_MUSIC, OPX_I_COOKING,
       OPX_I_MECHANICS, OPX_I_SEA, OPX_I_STARS, OPX_I_BOOKS, OPX_I_BOARD_GAMES, OPX_I_DOGS, OPX_I_OLD_WAR_STORIES, OPX_I_QUIET, OPX_INTERESTS };
static const char *const opx_interest_name[OPX_INTERESTS] = {
    "VEHICLES", "SNIPING", "SHOTGUNS", "ROCKETS", "RUNNING", "TURRETS", "MUSIC", "COOKING", "MECHANICS", "SEA", "STARS", "BOOKS", "BOARD GAMES", "DOGS", "OLD WAR STORIES", "QUIET",
};
#define OPX_I(n) ((uint16_t)(1u << (n)))
#define OPX_INTERESTS_MAX 3   /* the profile picks up to three */

/* the five backstory choices of the profile (docs/archive/outpost/OUTPOST.md 3.3, the story bible): one byte each in HALOPOST; six short options each, none a named colony. They fill the chat's
 * {HOME} {JOB} {LOSS} words, so each option reads inside "from %s" / "worked as %s" / "lost %s" (see the lines). */
enum { OPX_B_HOME, OPX_B_JOB, OPX_B_SERVICE, OPX_B_WHY, OPX_B_LOSS, OPX_BACKSTORY };
#define OPX_B_OPTIONS 6
static const char *const opx_backstory_title[OPX_BACKSTORY] = { "HOMETOWN", "CIVILIAN JOB", "SERVICE BEFORE", "WHY I JOINED", "DEFINING LOSS" };
static const char *const opx_backstory_option[OPX_BACKSTORY][OPX_B_OPTIONS] = {
    { "AN EARTH COAST CITY", "AN EARTH INLAND TOWN", "A MARS DOME CITY", "A SURVIVOR OF REACH", "AN OUTER COLONY FARM", "A SHIP FAMILY" },
    { "FARMHAND", "DOCK WORKER", "MEDIC'S AIDE", "PILOT'S APPRENTICE", "TEACHER", "HAULER" },
    { "MARINE RIFLEMAN", "NAVY HULL TECH", "CORPSMAN", "PILOT", "LOGISTICS", "ONE OF THE RING'S SURVIVORS" },
    { "DUTY", "A DEBT", "TO PROTECT SOMEONE", "REVENGE", "I SERVED BESIDE THE CHIEF", "I HEARD THE STORY" },
    { "A SHIP", "A SQUAD", "A HOME", "A SIBLING", "A MENTOR", "NOBODY" },
};

/* the six voices */
enum { OPX_V_STEADY, OPX_V_LOUD, OPX_V_QUIET, OPX_V_GENTLE, OPX_V_CHEERY, OPX_V_WIRED, OPX_VOICES };
static const char *const opx_voice_name[OPX_VOICES] = { "STEADY", "LOUD", "QUIET", "GENTLE", "CHEERY", "WIRED" };
/* a walk-in's archetype (seed % 6, docs/archive/outpost/OUTPOST.md 8.2) -> its voice */
enum { OPX_A_RIFLEMAN, OPX_A_GUNNER, OPX_A_SNIPER, OPX_A_MEDIC, OPX_A_DRIVER, OPX_A_RUNNER, OPX_ARCHETYPES };
static const uint8_t opx_archetype_voice[OPX_ARCHETYPES] = { OPX_V_STEADY, OPX_V_LOUD, OPX_V_QUIET, OPX_V_GENTLE, OPX_V_CHEERY, OPX_V_WIRED };

enum { OPX_K_SPARTAN, OPX_K_MARINE, OPX_K_ARMOURED, OPX_K_SIM, OPX_KINDS };
enum { OPX_MALE, OPX_FEMALE };
/* where the first clear that unlocks the bot is: the arena (1..8, docs/archive/outpost/OUTPOST.md 3.4) and the side */
enum { OPX_SIDE_FLOOD, OPX_SIDE_COVENANT, OPX_SIDE_FORERUNNER, OPX_SIDE_START, OPX_SIDE_ANY };
#define OPX_INTERESTED_M 1u      /* the bot's interested_in mask: bit 0 men, bit 1 women */
#define OPX_INTERESTED_F 2u

typedef struct {
    const char *callsign;
    uint8_t kind, gender, voice, talk;          /* talk: 1 (rarely) .. 4 (always first), the main companions keep ffb_people[].talk */
    uint8_t flirt, interested_in;               /* flirt lines from tier CLOSE when the profile's romance switch is on (docs/archive/outpost/OUTPOST.md 3.2) */
    uint16_t interests;                         /* 3 or 4 bits */
    const char *skill;                          /* the skill word of the plan's table (69's O3 owns the numbers) */
    uint8_t unlock_arena, unlock_side;
} opx_person_t;

static const opx_person_t opx_people[OPX_BOTS] = {
    { "REEF",     OPX_K_MARINE,          OPX_FEMALE, OPX_V_CHEERY, 4, 0, 0,                                  OPX_I(OPX_I_SEA) | OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_MECHANICS),                    "ANCHOR",   0, OPX_SIDE_START },
    { "KILN",     OPX_K_SPARTAN,         OPX_MALE,   OPX_V_STEADY, 2, 0, 0,                                  OPX_I(OPX_I_SHOTGUNS) | OPX_I(OPX_I_TURRETS) | OPX_I(OPX_I_OLD_WAR_STORIES) | OPX_I(OPX_I_BOARD_GAMES),   "GUNNER",   1, OPX_SIDE_FLOOD },
    { "QUILL",    OPX_K_SPARTAN,         OPX_FEMALE, OPX_V_GENTLE, 3, 0, 0,                                  OPX_I(OPX_I_BOOKS) | OPX_I(OPX_I_STARS) | OPX_I(OPX_I_QUIET) | OPX_I(OPX_I_MUSIC),                         "SCOUT",    5, OPX_SIDE_FLOOD },
    { "FLINT",    OPX_K_SPARTAN,         OPX_MALE,   OPX_V_QUIET,  1, 1, OPX_INTERESTED_F,                   OPX_I(OPX_I_SNIPING) | OPX_I(OPX_I_QUIET) | OPX_I(OPX_I_STARS) | OPX_I(OPX_I_DOGS),                        "SNIPER",   2, OPX_SIDE_FLOOD },
    { "SALVE",    OPX_K_SPARTAN,         OPX_FEMALE, OPX_V_GENTLE, 2, 1, OPX_INTERESTED_M | OPX_INTERESTED_F, OPX_I(OPX_I_COOKING) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_DOGS),                                            "MEDIC",    5, OPX_SIDE_FORERUNNER },
    { "TORQUE",   OPX_K_SPARTAN,         OPX_MALE,   OPX_V_CHEERY, 3, 1, OPX_INTERESTED_F,                   OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_MECHANICS) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_BOARD_GAMES),            "DRIVER",   3, OPX_SIDE_FLOOD },
    { "SLOE",     OPX_K_SPARTAN,         OPX_FEMALE, OPX_V_WIRED,  3, 1, OPX_INTERESTED_M,                   OPX_I(OPX_I_RUNNING) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_BOARD_GAMES),                                      "RUNNER",   2, OPX_SIDE_FORERUNNER },
    { "HASP",     OPX_K_SPARTAN,         OPX_MALE,   OPX_V_LOUD,   3, 0, 0,                                   OPX_I(OPX_I_SHOTGUNS) | OPX_I(OPX_I_COOKING) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_DOGS),                 "SHOTGUN",  4, OPX_SIDE_FLOOD },
    { "LANTERN",  OPX_K_SPARTAN,         OPX_FEMALE, OPX_V_QUIET,  2, 1, OPX_INTERESTED_F,                   OPX_I(OPX_I_STARS) | OPX_I(OPX_I_BOOKS) | OPX_I(OPX_I_QUIET) | OPX_I(OPX_I_MUSIC),                         "SCOUT",    6, OPX_SIDE_FLOOD },
    { "BRIGAND",  OPX_K_SPARTAN,         OPX_MALE,   OPX_V_LOUD,   3, 1, OPX_INTERESTED_F,                   OPX_I(OPX_I_ROCKETS) | OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_COOKING) | OPX_I(OPX_I_OLD_WAR_STORIES),   "DEMO",     7, OPX_SIDE_FLOOD },
    { "TALLOW",   OPX_K_SPARTAN,         OPX_FEMALE, OPX_V_STEADY, 2, 0, 0,                                  OPX_I(OPX_I_MECHANICS) | OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_TURRETS) | OPX_I(OPX_I_BOOKS),               "ENGINEER", 1, OPX_SIDE_COVENANT },
    { "GANTRY",   OPX_K_SPARTAN,         OPX_MALE,   OPX_V_LOUD,   3, 0, 0,                                  OPX_I(OPX_I_TURRETS) | OPX_I(OPX_I_OLD_WAR_STORIES) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_DOGS),            "GUNNER",   7, OPX_SIDE_COVENANT },
    { "BISCUIT",  OPX_K_MARINE,          OPX_MALE,   OPX_V_CHEERY, 4, 0, 0,                                  OPX_I(OPX_I_COOKING) | OPX_I(OPX_I_BOARD_GAMES) | OPX_I(OPX_I_DOGS) | OPX_I(OPX_I_MUSIC),                 "MARKSMAN", 4, OPX_SIDE_FORERUNNER },
    { "HOLLER",   OPX_K_MARINE,          OPX_MALE,   OPX_V_LOUD,   4, 0, 0,                                  OPX_I(OPX_I_TURRETS) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_RUNNING) | OPX_I(OPX_I_VEHICLES),                  "GUNNER",   3, OPX_SIDE_COVENANT },
    { "SPUD",     OPX_K_MARINE,          OPX_MALE,   OPX_V_CHEERY, 4, 1, OPX_INTERESTED_F,                   OPX_I(OPX_I_VEHICLES) | OPX_I(OPX_I_DOGS) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_SEA),                         "DRIVER",   1, OPX_SIDE_FORERUNNER },
    { "MOTHBALL", OPX_K_MARINE,          OPX_MALE,   OPX_V_QUIET,  1, 0, 0,                                  OPX_I(OPX_I_QUIET) | OPX_I(OPX_I_BOOKS) | OPX_I(OPX_I_OLD_WAR_STORIES) | OPX_I(OPX_I_SNIPING),             "SNIPER",   2, OPX_SIDE_COVENANT },
    { "NAILS",    OPX_K_ARMOURED, OPX_MALE,   OPX_V_STEADY, 2, 0, 0,                                  OPX_I(OPX_I_SHOTGUNS) | OPX_I(OPX_I_RUNNING) | OPX_I(OPX_I_OLD_WAR_STORIES),                               "SHOTGUN",  4, OPX_SIDE_COVENANT },
    { "PAPER",    OPX_K_MARINE,          OPX_MALE,   OPX_V_GENTLE, 2, 0, 0,                                  OPX_I(OPX_I_BOOKS) | OPX_I(OPX_I_QUIET) | OPX_I(OPX_I_COOKING) | OPX_I(OPX_I_BOARD_GAMES),                 "MEDIC",    5, OPX_SIDE_COVENANT },
    { "JUNEBUG",  OPX_K_MARINE,          OPX_FEMALE, OPX_V_WIRED,  3, 1, OPX_INTERESTED_M,                   OPX_I(OPX_I_RUNNING) | OPX_I(OPX_I_STARS) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_VEHICLES),                    "RUNNER",   6, OPX_SIDE_FORERUNNER },
    { "CINDER",   OPX_K_ARMOURED, OPX_FEMALE, OPX_V_WIRED,  3, 1, OPX_INTERESTED_M | OPX_INTERESTED_F, OPX_I(OPX_I_ROCKETS) | OPX_I(OPX_I_MUSIC) | OPX_I(OPX_I_COOKING) | OPX_I(OPX_I_BOARD_GAMES),            "DEMO",     6, OPX_SIDE_COVENANT },
    { "CHIEF (SIM)", OPX_K_SIM,         OPX_MALE,   OPX_V_STEADY, 1, 0, 0,                                  0,                                                                                                          "ANCHOR",   8, OPX_SIDE_ANY },
};
#endif

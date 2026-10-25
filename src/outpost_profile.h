/* OUTPOST, your Spartan (O4, docs/plans/OUTPOST.md section 3.3): the profile's picklists and the colour. Data and tiny pure functions (portable, host tested by tests/outpost_save_test.c).
 * Halo: DCE DEPARTURE, not OpenCE. The choices are original text for the 2554 story (strict canon: no named canon colony, Reach appears only as a survivor); the five backstory bytes feed the bots' chat tokens
 * {HOME} {JOB} {LOSS} (83, O8). The TAG replaces "Chief" in the chat and the CARNAGE REPORT in OUTPOST. Never the Master Chief: nothing here selects his model or name. */
#ifndef DCE_OUTPOST_PROFILE_H
#define DCE_OUTPOST_PROFILE_H

#include <stdint.h>
#include "outpost_save.h"

/* the 16 interests (a bit each in ops_t.interests, three at most); each bot has 3 to 4 (83) */
static const char *const opp_interest_names[OPS_INTEREST_BITS] = {
    "VEHICLES", "SNIPING", "SHOTGUNS", "ROCKETS", "RUNNING", "TURRETS", "MUSIC", "COOKING",
    "MECHANICS", "THE SEA", "STARS", "BOOKS", "BOARD GAMES", "DOGS", "OLD WAR STORIES", "QUIET"
};
enum { OPP_HOMETOWN, OPP_JOB, OPP_SERVICE, OPP_WHY, OPP_LOSS, OPP_FIELDS };   /* ops_t.backstory[] index */
static const char *const opp_field_names[OPP_FIELDS] = { "HOMETOWN", "CIVILIAN JOB", "SERVICE BEFORE", "WHY I JOINED", "DEFINING LOSS" };
static const char *const opp_field_notes[OPP_FIELDS] = {
    "Where you grew up. Your squad will ask.",
    "What you did before the program took adult volunteers.",
    "Any service before the SPARTAN-IV program.",
    "Why you put your name down.",
    "The thing the war cost you. Your squad will remember it."
};
static const char *const opp_choices[OPP_FIELDS][OPS_BACKSTORY_CHOICES] = {
    { "A FARM WORLD", "A MINING TOWN", "A SHIPYARD CITY", "A SPACE STATION", "A SEA COLONY", "A FRONTIER STEAD" },
    { "HULL RIGGER", "FIELD MEDIC", "TEACHER", "FARMER", "MECHANIC", "SUPPLY CLERK" },
    { "NONE, CIVILIAN", "UNSC MARINES", "UNSC NAVY", "COLONIAL MILITIA", "MEDICAL CORPS", "ENGINEERS" },
    { "TO PAY A DEBT", "TO PROTECT HOME", "FOR THE PAY", "FOR A LOST FRIEND", "TO SEE THE STARS", "NOTHING LEFT AT HOME" },
    { "A LOST HOME", "A LOST FRIEND", "A LOST SHIP", "A LOST YEAR", "A BROKEN PROMISE", "NOTHING YET" }
};

/* The armour colour from the slider (0..255 = the hue circle), as 0xffRRGGBB: a strong, fairly bright colour so it reads on the armour. Integer only; 6 sectors of 43 (255 / 6 = 42.5). */
static inline uint32_t opp_colour_argb(unsigned colour) {
    const unsigned s = 190, v = 235;                   /* saturation and value out of 255 */
    const unsigned h = colour % 256u, sector = h * 6u / 256u, rem = (h * 6u) % 256u;
    const unsigned p = v * (255u - s) / 255u, q = v * (255u - s * rem / 256u) / 255u, t = v * (255u - s * (256u - rem) / 256u) / 255u;
    unsigned r, g, b;
    switch (sector) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return 0xff000000u | r << 16 | g << 8 | b;
}

/* The TAG's next character in the order A-Z then 0-9, wrapping; dir +1 / -1. */
static inline char opp_tag_step(char c, int dir) {
    int i = c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? 26 + (c - '0') : 0;
    i = ((i + (dir < 0 ? 35 : 1)) % 36);
    return (char)(i < 26 ? 'A' + i : '0' + (i - 26));
}

#endif

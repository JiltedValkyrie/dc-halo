/* Player callsigns: the pool a new player is given, and the names nobody may take.
   Plain header, no dependencies: the menu, the settings loader, the boot code and the match
   HUD all include it. */
#ifndef DCE_MP_PLAYER_NAME_H
#define DCE_MP_PLAYER_NAME_H

#include <stdint.h>

#define MP_NAME_CHARS 8u   /* the menu's name field (MENU_MP_NAME_LEN) */

/* The match bots' names, one per persona row. The HUD indexes them by row. */
#define MP_BOT_NAME_LIST \
    "Gad8008", "AceReddick", "Baronmind", "Knuckles", "Amy", "Belladonna", "Valkyrie", \
    "Hazuki", "Sandbagger", "Tails", "Kitten", "Razorwind", "Sonic", "Asmonbald"

#define MP_NAME_POOL_COUNT 30u

/* Names a new player is given, in capitals as the name editor stores them. */
static const char *const mp_name_pool[MP_NAME_POOL_COUNT] = {
    "ZEPHYR", "HUNTER", "REAPER", "GHOST", "KESTREL", "NOMAD", "JACKAL", "RAVEN",
    "TALON", "WRAITH", "BANSHEE", "COBALT", "EMBER", "FROST", "GRANITE", "HALCYON",
    "ION", "JUNIPER", "KODIAK", "LANCER", "MAKO", "NOVA", "ONYX", "PYRE",
    "QUILL", "ROOK", "SABLE", "TUNDRA", "UMBRA", "VECTOR",
};

/* Names no player may type or be given: the two reserved ones and every bot name. */
static const char *const mp_name_reserved_list[] = {
    "Jilt" "ed", "Valkyrie", MP_BOT_NAME_LIST,
};

static inline char mp_name_upper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

/* 1 when a and b are the same name, ignoring case. */
static inline int mp_name_same(const char *a, const char *b) {
    while (*a && *b) {
        if (mp_name_upper(*a) != mp_name_upper(*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

/* 1 when name is reserved. */
static inline int mp_name_reserved(const char *name) {
    const unsigned count =
        (unsigned)(sizeof(mp_name_reserved_list) / sizeof(mp_name_reserved_list[0]));
    for (unsigned i = 0; i < count; i++) {
        if (mp_name_same(name, mp_name_reserved_list[i]))
            return 1;
    }
    return 0;
}

/* Writes pool name number (pick mod the pool size) into out, MP_NAME_CHARS + 1 bytes. */
static inline void mp_name_pick(char *out, uint32_t pick) {
    const char *src = mp_name_pool[pick % MP_NAME_POOL_COUNT];
    unsigned n = 0;
    while (src[n] && n < MP_NAME_CHARS) {
        out[n] = src[n];
        n++;
    }
    while (n <= MP_NAME_CHARS)
        out[n++] = 0;
}

#endif

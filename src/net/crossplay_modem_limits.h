/* Which public rows a modem console may join. Shared by the game list and the join path.
 * Auto-detected link, no player setting. Plain C, no KOS, so host tests can read it.
 * CROSSPLAY_MODEM_LIMITS_FINAL is 0 while the numbers are placeholders. */
#ifndef DCE_CROSSPLAY_MODEM_LIMITS_H
#define DCE_CROSSPLAY_MODEM_LIMITS_H
#include <string.h>

#define CROSSPLAY_MODEM_LIMITS_FINAL 0
#define CROSSPLAY_MODEM_MAX_PLAYERS 2u   /* the row's slots: a host can fill them mid match */

enum crossplay_modem_verdict {
    CROSSPLAY_MODEM_OK, CROSSPLAY_MODEM_PLAYERS, CROSSPLAY_MODEM_MODE, CROSSPLAY_MODEM_VEHICLES, CROSSPLAY_MODEM_HOST
};
/* engine: list field 4, 1 CTF, 2 Slayer, 3 Oddball, 4 King, 5 Race. The list does not say
 * whether vehicles are on, so a map that can have them counts as having them. */
static inline int crossplay_modem_map_has_vehicles(const char *map) {
    static const char *const heavy[] = {"bloodgulch", "sidewinder", "dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland"};
    for (unsigned i = 0; i < sizeof heavy / sizeof heavy[0]; i++) if (!strcmp(map, heavy[i])) return 1;
    return 0;
}
/* vehicles_off: the row's real settings say none, known only after admission; pass 0 from the list. */
static inline unsigned crossplay_modem_judge(unsigned capacity, unsigned engine, const char *map, int vehicles_off) {
    if (capacity > CROSSPLAY_MODEM_MAX_PLAYERS) return CROSSPLAY_MODEM_PLAYERS;
    if (engine != 2) return CROSSPLAY_MODEM_MODE;
    if (!vehicles_off && crossplay_modem_map_has_vehicles(map)) return CROSSPLAY_MODEM_VEHICLES;
    return CROSSPLAY_MODEM_OK;
}
/* A whole row. Only the official server slows its sending for a modem, and its rules are on foot. */
static inline unsigned crossplay_modem_row(int official, unsigned capacity, unsigned engine, const char *map) {
    return official ? crossplay_modem_judge(capacity, engine, map, 1) : CROSSPLAY_MODEM_HOST;
}
static inline const char *crossplay_modem_reason(unsigned verdict) {
    switch (verdict) {
    case CROSSPLAY_MODEM_PLAYERS: return "Too many players for a modem";
    case CROSSPLAY_MODEM_MODE: return "This mode is too heavy for a modem";
    case CROSSPLAY_MODEM_VEHICLES: return "Vehicles are too heavy for a modem";
    case CROSSPLAY_MODEM_HOST: return "MODEM RESTRICTED: official server only";
    default: return "";
    }
}
#endif

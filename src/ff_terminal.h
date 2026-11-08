/* FIREFIGHT / OUTPOST buy terminal (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only; OpenCE has no Firefight, no shop and no currency: the user's request 2026-10-27).
 * A run starts with the pistol, the assault rifle and two frag grenades only (no weapon lies on the ring any more: level.c firefight_ring_rows keeps the grenades, the health and the
 * ammo boxes). At the centre of the spawn ring stands the cryo bay's computer bank of The Pillar of Autumn (FFT_MODEL_NAME, a10 tag; tools/assets/ff_terminal_model.py copies it into
 * the other host maps), drawn 80 % opaque, never solid (no object collision, so it stops no body, no shot and no sight line). On foot within FFT_USE_R of it the action button opens
 * this menu at ANY time: WEAPONS and VEHICLES, each row a name and a price in SUPPLY, paid from the OUTPOST BALANCE at once. A green glow lies under it always and,
 * between waves (before wave 1 and in a wave's break), a marker stands over it. The menu NEVER pauses the game (tester report b8: it stalled the other player in co-op): the world keeps running, the player's risk.
 * The rules and the numbers are here, host tested by tests/ff_terminal_test.c; level.c draws the menu and acts on fft_input's answer. */
#ifndef DCE_FF_TERMINAL_H
#define DCE_FF_TERMINAL_H

#include <stdint.h>
#include "sh4zam/shz_sh4zam.h"
#include "menu.h"     /* INPUT_* (controls_dc_menu_input's bits) */
#include "weapon.h"   /* WPN_* */

#define FFT_MODEL_NAME "levels\\a10\\devices\\h computer bank\\h computer bank"   /* the cryo bay's computer bank (a10 placements in a10a / a10f), 124 triangles */
#define FFT_USE_R 1.0f          /* wu: the prompt and the action, on foot only (her rule: 1 wu, so it is not used by accident at the spawn) */
#define FFT_USE_DZ 1.0f         /* wu: the player's feet within this of the terminal's base, up or down */
#define FFT_ALPHA 0.8f          /* drawn 80 % opaque: it reads as no obstacle */
#define FFT_START_BACK 2.0f     /* wu: a flat arena's player start stands this far behind the terminal, facing it (the start was the ring's centre) */
#define FFT_MARKER_LIFT 0.8f    /* wu over the terminal's base where the marker's shaft starts (the bank is about 1 wu tall, half that at FFT_SCALE) */
#define FFT_MARKER_SHAFT 1.2f   /* wu of shaft */
#define FFT_MARKER_RGB 0xff40ff60u   /* green as the health packs' beacon (src/ff_beacon.h ffl_rgb(GP_PICKUP_HEALTH)); tester report b8 */
#define FFT_SCALE 0.5f          /* the bank is drawn at half width and height (tester report b8; its tag is about 1 wu tall) */
#define FFT_VEHICLES_LIVE 2     /* bought vehicles alive at once; one of each type */

/* PRICES in SUPPLY (placeholders, her numbers to tune). Weapons by tier; only the weapons this host's pak holds (world and first person model) are listed. */
#define FFT_COST_PISTOL 5
#define FFT_COST_RIFLE 10
#define FFT_COST_PLASMA_PISTOL 10
#define FFT_COST_SHOTGUN 20
#define FFT_COST_PLASMA_RIFLE 20
#define FFT_COST_NEEDLER 20
#define FFT_COST_SNIPER 35
#define FFT_COST_ROCKET 60
/* Vehicles: only the types a FIREFIGHT run makes (level.c firefight_vehicles_load: the host's Warthog; the Ghost on a COVENANT run whose host has one). The Scorpion (120) and the Banshee
 * (150) are not offered: no run loads their model or engine loop (the Banshee is a kinematic path ship in the port), so offering them would cost RAM on every run. */
#define FFT_COST_WARTHOG 40
#define FFT_COST_GHOST 50
#define FFT_COST_SCORPION 120   /* not offered (see above) */
#define FFT_COST_BANSHEE 150    /* not offered (see above) */
/* GEAR tab (#80, her order 2026-11-07: OUTPOST is hard even on Easy; names are placeholders for Gouache). OVERSHIELD: the OpenCE over shield pickup's state at once (gameplay.c GP_PICKUP_SHIELD,
 * players.c :4422), refused like the pickup when the shield is already over 100 or charging. ADRENALINE: a charge; #117 (her ruling 2026-11-08): a player who dies holding one is DOWNED
 * (friends alive or not) and gets up where he fell when he presses the action key (half health and shield, 2 s invulnerable: firefight_player_up) WITH the overshield; he may also wait
 * for a friend's revive or the countdown. At most FFT_ADRENALINE_MAX are bought a run (the counter resets with each run); EASY adds FFT_ADRENALINE_FREE_EASY free at the run's start,
 * not counted in the bought ones. */
#define FFT_COST_ADRENALINE 250
#define FFT_COST_OVERSHIELD 150
#define FFT_ADRENALINE_MAX 3
#define FFT_ADRENALINE_FREE_EASY 1   /* #117: EASY's free charge, outside FFT_ADRENALINE_MAX */

enum { FFT_TAB_WEAPONS, FFT_TAB_VEHICLES, FFT_TAB_GEAR, FFT_TABS };
enum { FFT_V_WARTHOG, FFT_V_GHOST, FFT_VEHICLE_KINDS };
enum { FFT_ACT_NONE, FFT_ACT_MOVE, FFT_ACT_BUY, FFT_ACT_CLOSE };
enum { FFT_G_ADRENALINE, FFT_G_OVERSHIELD, FFT_GEAR_KINDS };
enum { FFT_OK, FFT_SHORT, FFT_OWNED, FFT_LIMIT, FFT_MAX, FFT_CHARGED };   /* a row: buyable, BALANCE too low, carried already, the vehicle limit, ADRENALINE bought FFT_ADRENALINE_MAX, OVERSHIELD already on */
#define FFT_ROWS_MAX 8

typedef struct { uint8_t item; uint16_t cost; const char *name; } fft_item_t;
/* the WEAPONS tab in tier order; item = WPN_* */
static const fft_item_t fft_weapons[WPN_TYPES] = {
    { WPN_PISTOL, FFT_COST_PISTOL, "PISTOL" },                { WPN_RIFLE, FFT_COST_RIFLE, "ASSAULT RIFLE" },
    { WPN_PLASMA_PISTOL, FFT_COST_PLASMA_PISTOL, "PLASMA PISTOL" }, { WPN_SHOTGUN, FFT_COST_SHOTGUN, "SHOTGUN" },
    { WPN_PLASMA_RIFLE, FFT_COST_PLASMA_RIFLE, "PLASMA RIFLE" }, { WPN_NEEDLER, FFT_COST_NEEDLER, "NEEDLER" },
    { WPN_SNIPER, FFT_COST_SNIPER, "SNIPER RIFLE" },          { WPN_ROCKET, FFT_COST_ROCKET, "ROCKET LAUNCHER" },
};
/* the VEHICLES tab; item = FFT_V_* */
static const fft_item_t fft_vehicles[FFT_VEHICLE_KINDS] = {
    { FFT_V_WARTHOG, FFT_COST_WARTHOG, "WARTHOG" }, { FFT_V_GHOST, FFT_COST_GHOST, "GHOST" },
};
/* the GEAR tab; item = FFT_G_* */
static const fft_item_t fft_gear[FFT_GEAR_KINDS] = {
    { FFT_G_ADRENALINE, FFT_COST_ADRENALINE, "BIOFOAM" }, { FFT_G_OVERSHIELD, FFT_COST_OVERSHIELD, "OVERSHIELD" },
};
static const char *const fft_tab_names[FFT_TABS] = { "WEAPONS", "VEHICLES", "GEAR" };

typedef struct {
    uint8_t open, tab, row;
    uint8_t paused;        /* always 0 since the b8 report: the menu never pauses the game (kept for the dim and the note) */
    unsigned previous;     /* the menu input of the last frame: an edge is a press */
} fft_t;

/* The rows of a tab offered on this run: offered bit i = fft_weapons[i] (by WPN_* kind) / fft_vehicles[i]. Returns the count, out[] the table indices. */
static inline unsigned fft_rows(unsigned tab, uint32_t weapon_mask, uint32_t vehicle_mask, uint8_t out[FFT_ROWS_MAX]) {
    unsigned n = 0;
    if (tab == FFT_TAB_GEAR) { for (unsigned i = 0; i < FFT_GEAR_KINDS; i++) out[n++] = (uint8_t)i; return n; }   /* both rows, every run */
    if (tab == FFT_TAB_WEAPONS) { for (unsigned i = 0; i < WPN_TYPES && n < FFT_ROWS_MAX; i++) if (weapon_mask >> fft_weapons[i].item & 1u) out[n++] = (uint8_t)i; }
    else for (unsigned i = 0; i < FFT_VEHICLE_KINDS && n < FFT_ROWS_MAX; i++) if (vehicle_mask >> fft_vehicles[i].item & 1u) out[n++] = (uint8_t)i;
    return n;
}

/* Opens on the WEAPONS tab's first row; paused: the game stops while it is open (no wave running). Every input held now counts as held. */
static inline void fft_open(fft_t *t, int paused) { t->open = 1; t->tab = FFT_TAB_WEAPONS; t->row = 0; t->paused = (uint8_t)(paused != 0); t->previous = ~0u; }
static inline void fft_close(fft_t *t) { t->open = 0; t->paused = 0; }

/* One frame of menu input (held bits). rows: the open tab's row count. L / R or LEFT / RIGHT the tab, UP / DOWN the row (wrapping), A buys the row, B closes. */
/* The menu's input bits with the pad's START read as CLOSE (the review 2026-10-27: controls_dc_menu_input maps START to INPUT_ACCEPT, which is BUY here; CONTROLS.md
 * says B or START closes): start_down 1 takes ACCEPT out and puts BACK in. A and Enter stay BUY. */
static inline unsigned fft_menu_bits(unsigned input, int start_down) {
    if (start_down) input = (input & ~(unsigned)INPUT_ACCEPT) | INPUT_BACK;
    return input;
}
static inline int fft_input(fft_t *t, unsigned held, unsigned rows) {
    const unsigned pressed = held & ~t->previous;
    t->previous = held;
    if (!t->open) return FFT_ACT_NONE;
    if (pressed & INPUT_BACK) return FFT_ACT_CLOSE;
    if (pressed & (INPUT_TAB_PREV | INPUT_TAB_NEXT | INPUT_LEFT | INPUT_RIGHT)) {
        t->tab = (uint8_t)((t->tab + ((pressed & (INPUT_TAB_PREV | INPUT_LEFT)) ? FFT_TABS - 1u : 1u)) % FFT_TABS);   /* L / LEFT the tab before, R / RIGHT the next, wrapping */
        t->row = 0;
        return FFT_ACT_MOVE;
    }
    if (rows && (pressed & (INPUT_UP | INPUT_DOWN))) {
        t->row = (uint8_t)((t->row + ((pressed & INPUT_DOWN) ? 1u : rows - 1u)) % rows);
        return FFT_ACT_MOVE;
    }
    if (t->row >= rows) t->row = rows ? (uint8_t)(rows - 1u) : 0;
    if ((pressed & INPUT_ACCEPT) && rows) return FFT_ACT_BUY;
    return FFT_ACT_NONE;
}

/* A row's state: OWNED (a weapon carried; a vehicle of that type of the terminal's alive), LIMIT (FFT_VEHICLES_LIVE bought vehicles alive), SHORT (BALANCE below the cost), else OK. */
static inline int fft_row_state(uint32_t balance, uint16_t cost, int owned, int at_limit) {
    if (owned) return FFT_OWNED;
    if (at_limit) return FFT_LIMIT;
    return balance < cost ? FFT_SHORT : FFT_OK;
}

/* A GEAR row's state: MAX (ADRENALINE bought FFT_ADRENALINE_MAX this run), CHARGED (OVERSHIELD: the shield is over 100 or charging already, as the pickup's gate), SHORT, else OK. */
static inline int fft_gear_state(uint32_t balance, uint16_t cost, unsigned kind, unsigned adrenaline_bought, int charged) {
    if (kind == FFT_G_ADRENALINE && adrenaline_bought >= FFT_ADRENALINE_MAX) return FFT_MAX;
    if (kind == FFT_G_OVERSHIELD && charged) return FFT_CHARGED;
    return balance < cost ? FFT_SHORT : FFT_OK;
}
/* #117: the charges held: the bought ones and the free ones (EASY) less the used. */
static inline unsigned fft_adrenaline_held(unsigned bought, unsigned free_n, unsigned used) { return bought + free_n > used ? bought + free_n - used : 0u; }
/* The charge keeps him down: he died holding one and nothing blocks it (blocked: the kill floor or a kill volume killed him where he cannot stand - a get-up there would die again on the
 * next tick and burn every charge). The level downs him then even with no friend to come, and the run does not end while he lies there holding it (the countdown still runs). */
static inline int fft_adrenaline_hold(unsigned held, int blocked) { return held > 0u && !blocked; }
/* The get-up: downed, a charge held, not blocked, the action key pressed this frame. */
static inline int fft_adrenaline_use(int downed, unsigned held, int blocked, int pressed) { return downed && pressed && fft_adrenaline_hold(held, blocked); }

/* The BALANCE the terminal spends: the saved OUTPOST BALANCE plus the SUPPLY crates taken this run (paid into the save at the run's end, firefight_outpost_award) less what the
 * terminal took of them. */
static inline uint32_t fft_balance(uint32_t saved, uint32_t loot, uint32_t loot_spent) { return saved + (loot > loot_spent ? loot - loot_spent : 0u); }
/* Spends cost: the saved BALANCE first, the run's crates for the rest (loot_spent grows: the run's end pays loot - loot_spent into the BALANCE, EARNED still counts every crate).
 * 0 and nothing changes when the BALANCE is short. */
static inline int fft_spend(uint32_t *saved, uint32_t loot, uint32_t *loot_spent, uint32_t cost) {
    if (fft_balance(*saved, loot, *loot_spent) < cost) return 0;
    const uint32_t from_saved = *saved < cost ? *saved : cost;
    *saved -= from_saved;
    *loot_spent += cost - from_saved;
    return 1;
}

/* The marker shows between waves only (before wave 1, a wave's break); the menu never pauses. */
static inline int fft_between_waves(int state_pre, int state_break) { return state_pre || state_break; }

/* On foot, the feet within FFT_USE_R of the terminal's base across the floor and FFT_USE_DZ up or down. */
static inline int fft_in_reach(const float term[3], const float feet[3], int on_foot) {
    if (!on_foot) return 0;
    const float dz = feet[2] - term[2];
    if (dz > FFT_USE_DZ || dz < -FFT_USE_DZ) return 0;
    return shz_vec2_distance_sqr(shz_vec2_init(term[0], term[1]), shz_vec2_init(feet[0], feet[1])) <= FFT_USE_R * FFT_USE_R;
}

#endif

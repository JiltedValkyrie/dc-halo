/* Player pistol/rifle inventory, reload, recoil and BSP impacts. Pointer-free
 * state may be copied for pause/checkpoints. Actor damage belongs to gameplay.c. */
#ifndef WEAPON_H
#define WEAPON_H

#define WPN_MAG 12
#define WPN_RESERVE 48
#define WPN_FIRE_INTERVAL 0.30f /* OpenCE a10 pistol: 3.5 rounds/s, gated to 9 ticks at 30 Hz. */
#define WPN_RELOAD_TIME 2.2f   /* the reload animations run 2.2 s */
#define WPN_RANGE 80.0f
#define WPN_IMPACTS 8
#define WPN_IMPACT_LIFE 0.35f

enum { WPN_EV_FIRE = 1, WPN_EV_DRY = 2, WPN_EV_RELOAD = 4, WPN_EV_HIT = 8 };
enum { WPN_PISTOL, WPN_RIFLE, WPN_TYPES };

typedef struct { float pos[3], normal[3], age; } wpn_impact;
typedef struct { int mag, reserve, owned; } weapon_slot_t;

typedef struct {
    int mag, reserve;
    float cooldown, reload_t, kick, flash;   /* kick/flash: 1 right after a shot, decays to 0 */
    wpn_impact impacts[WPN_IMPACTS];
    int next_impact;
    unsigned kind;
    weapon_slot_t slots[WPN_TYPES]; /* Inactive inventory; active mag/reserve above are authoritative. */
} weapon_t;

void weapon_init(weapon_t *w);
/* Advance one frame. eye/dir: where the player looks (dir unit length). Returns WPN_EV_* bits. */
int weapon_update(weapon_t *w, float dt, int fire_held, int reload_pressed, const float eye[3], const float dir[3]);
/* 0..1 how far the gun is lowered (reloading). */
float weapon_lowered(const weapon_t *w);
int weapon_select(weapon_t *w, unsigned kind);
int weapon_switch(weapon_t *w);
unsigned weapon_give(weapon_t *w, unsigned kind, unsigned rounds);
unsigned weapon_add_ammo(weapon_t *w, unsigned kind, unsigned rounds);
unsigned weapon_ammo_room(const weapon_t *w, unsigned kind);
unsigned weapon_pickup_room(const weapon_t *w, unsigned kind);
int weapon_mag_capacity(const weapon_t *w);
float weapon_damage(const weapon_t *w);
float weapon_range(const weapon_t *w);

#endif

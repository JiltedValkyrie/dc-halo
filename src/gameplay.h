/* Bounded campaign combat. Positions use Halo world units, Z up, at actor feet.
 * All state is pointer-free: copying gameplay_t makes a checkpoint snapshot.
 * Collision/renderer/audio ownership remains with the caller. */
#ifndef GAMEPLAY_H
#define GAMEPLAY_H

#include <stdint.h>

#define GP_MAX_ACTORS 32
#define GP_MAX_PICKUPS 32
#define GP_MAX_DROP_RESIDENT (GP_MAX_PICKUPS / 2)
#define GP_MAX_PERSISTENT 512
#define GP_MAX_WAYPOINTS 8
#define GP_MAX_GRENADES 8
#define GP_STEP (1.0f / 30.0f)
#define GP_PLAYER_HEIGHT 0.55f
#define GP_PLAYER_CROUCH_HEIGHT 0.30f
#define GP_PLAYER_RADIUS 0.20f
#define GP_INVALID_ID UINT32_MAX
#define GP_WEAPON_KINDS 4          /* == WPN_TYPES (weapon.h), checked in level.c */
#define GP_GRENADE_TYPES 2         /* matg grenades: 0 human fragmentation, 1 covenant plasma */
#define GP_GRENADE_MAX 4           /* matg grenades[].maximum count (a10: 4 of each) */
#define GP_NO_WEAPON 0xFFu         /* gameplay_actor_t.weapon: unarmed (OpenCE actor variant without a weapon) */
#define GP_WEAPON_UNKNOWN 0xFEu    /* armed, weapon not given by the caller (tests, actors without a variant row) */

enum { GP_NEUTRAL, GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL };
enum { GP_CREW, GP_MARINE, GP_GRUNT, GP_JACKAL, GP_ELITE, GP_HUNTER };
enum { GP_IDLE, GP_MOVE, GP_ATTACK, GP_DEAD };
/* gameplay_actor_t.aim_flags: biped tag unit flag bits the aim assist reads (unit_definitions.h:42,44) */
enum { GP_AIM_INCONSEQUENTIAL = 1, GP_AIM_IGNORED = 2 };
/* Pickup kinds carry the grenade type / weapon kind: GP_PICKUP_GRENADE + type, GP_PICKUP_WEAPON + kind, GP_PICKUP_AMMO + kind
 * (kind = WPN_* of weapon.h, the weapons.bin record order). */
enum { GP_PICKUP_HEALTH, GP_PICKUP_SHIELD, GP_PICKUP_GRENADE,
       GP_PICKUP_WEAPON = GP_PICKUP_GRENADE + GP_GRENADE_TYPES,
       GP_PICKUP_AMMO = GP_PICKUP_WEAPON + GP_WEAPON_KINDS,
       GP_PICKUP_KINDS = GP_PICKUP_AMMO + GP_WEAPON_KINDS };
enum { GP_EVENT_PLAYER_HURT = 1, GP_EVENT_PLAYER_DEAD = 2,
       GP_EVENT_ACTOR_SHOT = 4, GP_EVENT_ACTOR_DEAD = 8,
       GP_EVENT_PICKUP = 16, GP_EVENT_EXPLOSION = 32 };
#define GP_DAMAGE_SOURCE_FRAG_GRENADE (UINT32_MAX - 1u)
enum { GP_SPAWN_FULL = -1, GP_SPAWN_DEAD = -2, GP_SPAWN_INVALID = -3 };

typedef struct {
    uint32_t id, model_tag, variant_tag;
    uint16_t encounter, persist;
    uint8_t occupied, kind, faction, state;
    float pos[3], yaw, health, shield, radius, height;
    float autoaim_width;   /* biped tag autoaim_width (bipeds.c:1070), the aim pill; radius stays the hit sphere */
    float cooldown, last_seen, flash, hurt, death_age;
    int16_t target; /* -2 none, -1 player, otherwise actor slot. */
    uint8_t waypoint_count, waypoint, sidestep;
    uint8_t aim_flags;     /* GP_AIM_*: _unit_is_inconsequential_bit (19), _unit_ignored_by_autoaiming_bit (21) of the biped tag unit flags (0x17c) */
    uint8_t weapon;        /* WPN_* kind the actor variant carries (actors.c:2440 actor_customize_unit), GP_NO_WEAPON, GP_WEAPON_UNKNOWN */
    uint8_t grenades, grenade_type;   /* actors.c:2459: grenade count and type (GP_NO_WEAPON: none) */
    uint8_t pad;
    float waypoints[GP_MAX_WAYPOINTS][3], last_target[3];
} gameplay_actor_t;

typedef struct {
    uint32_t id;
    float pos[3], yaw, health, shield;
    uint8_t dead, waypoint;
} gameplay_persistent_t;

typedef struct {
    uint32_t id, model_tag;
    float pos[3];
    uint16_t amount;
    uint8_t occupied, kind;
} gameplay_pickup_t;

typedef struct {
    uint32_t id, model_tag;
    float pos[3];
    uint16_t remaining;
    uint8_t kind;
} gameplay_pickup_save_t;

typedef struct {
    float pos[3], velocity[3], fuse;
    uint8_t active, faction;
} gameplay_grenade_t;

typedef struct {
    float health, shield, hurt_delay, damage_flash;
    uint8_t dead, invulnerable, grenades, crouched;   /* grenades: human fragmentation */
    uint8_t god_mode, plasma_grenades;
    /* last damage: where it came from (the HUD's damage arrows, OpenCE player_effects.c:1282) and a counter that changes with each hit */
    float hit_source[3];
    uint32_t hit_serial;
} gameplay_player_t;

typedef struct {
    /* Trace returns unobstructed fraction [0,1]. NULL means no world geometry.
     * Move performs collision/ground following; return 1 if blocked by wall.
     * No callback may add/remove actors during gameplay_update(). */
    float (*trace)(void *user, const float from[3], const float to[3], float radius);
    int (*move)(void *user, float pos[3], const float delta[3]);
    /* For GP_EVENT_PLAYER_HURT only: id is the source actor-variant tag (or the
     * GP_DAMAGE_SOURCE_* sentinel), and target[0] carries OpenCE damage scale. */
    void (*event)(void *user, unsigned kind, uint32_t actor_id,
                  const float pos[3], const float target[3]);
    void *user;
} gameplay_world_t;

typedef struct {
    gameplay_player_t player;
    gameplay_actor_t actors[GP_MAX_ACTORS];
    gameplay_pickup_t pickups[GP_MAX_PICKUPS];
    gameplay_grenade_t grenades[GP_MAX_GRENADES];
    gameplay_persistent_t persistent[GP_MAX_PERSISTENT];
    gameplay_pickup_save_t pickup_save[GP_MAX_PERSISTENT];
    float player_pos[3], accumulator;
    uint32_t rng, tick, events, dropped_ticks;
    uint16_t persistent_count, pickup_save_count;
    uint8_t difficulty, friendly_fire, sense_cursor;
} gameplay_t;

typedef struct { unsigned kind, amount; uint32_t id; } gameplay_collected_t;
/* Indexed by weapon kind. Unowned ammo room=0; weapon room includes magazine. */
typedef struct { unsigned ammo[GP_WEAPON_KINDS], weapon[GP_WEAPON_KINDS]; } gameplay_inventory_room_t;

void gameplay_init(gameplay_t *g, unsigned difficulty, uint32_t seed);
/* Preserve persistent actor/pickup history and player inventory across BSP loads.
 * In-flight projectiles disappear at a loading boundary. */
void gameplay_clear_actors(gameplay_t *g);
/* Free one resident slot without erasing its persistent state. */
void gameplay_suspend_actor(gameplay_t *g, int actor);
/* Source ai_erase deletes an actor, including its dormant state. */
void gameplay_forget_actor(gameplay_t *g, uint32_t id);
int gameplay_spawn(gameplay_t *g, uint32_t id, uint16_t encounter,
                   uint32_t model_tag, uint8_t kind, uint8_t faction,
                   const float pos[3], float yaw);
int gameplay_set_waypoints(gameplay_t *g, int actor, const float (*points)[3], unsigned count);
int gameplay_living_count(const gameplay_t *g, uint16_t encounter);
void gameplay_remove_encounter(gameplay_t *g, uint16_t encounter, int killed);
void gameplay_update(gameplay_t *g, float dt, const float player_feet[3], const gameplay_world_t *world);
unsigned gameplay_take_events(gameplay_t *g);
void gameplay_damage_player(gameplay_t *g, float damage, const gameplay_world_t *world);
void gameplay_damage_actor(gameplay_t *g, int actor, float damage, const gameplay_world_t *world);
/* Normalized body health for the campaign ai_strength predicate; shields excluded. */
float gameplay_actor_body_vitality(const gameplay_actor_t *actor);
/* Unit or non-unit dir accepted. Returns nearest actor slot, -1 for miss/wall.
 * Allies block shots; damage follows g->friendly_fire (off by default). */
int gameplay_hitscan(gameplay_t *g, const float origin[3], const float dir[3],
                     float range, float damage, const gameplay_world_t *world);
int gameplay_spawn_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag,
                          unsigned kind, unsigned amount, const float pos[3]);
/* Evict distant resident pickups; restore nearby persistent drops (model_tag=0).
 * Call at the residency refresh rate, not once per actor or once per tick. */
void gameplay_update_pickup_residency(gameplay_t *g, const float pos[3], float range);
/* Collect at most one pickup. Ammo room supplied by current weapon inventory.
 * Health/shield/grenades applied here; caller applies returned ammo/weapon. */
int gameplay_collect(gameplay_t *g, const float pos[3], unsigned ammo_room,
                      gameplay_collected_t *out, const gameplay_world_t *world);
int gameplay_collect_inventory(gameplay_t *g, const float pos[3], const gameplay_inventory_room_t *room,
                                gameplay_collected_t *out, const gameplay_world_t *world);
/* Throw consumes grenade only when a projectile slot is available. */
int gameplay_throw_grenade(gameplay_t *g, const float eye[3], const float dir[3]);

#endif

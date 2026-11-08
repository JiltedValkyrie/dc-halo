/* FIREFIGHT, the arena side (docs/archive/firefight/FIREFIGHT.md; piece A). Portable (no KOS), host tested by tests/firefight_test.c; level.c level_firefight hosts it.
 *
 * DEPARTURE, not OpenCE: OpenCE has no Firefight (a Halo 3: ODST idea). The user asked for it (2026-10-24); the lead approved it as an extras mode of the
 * main menu, like DREAMCAST MAGIC. It never touches a campaign save. What it reuses is the real game (actors, weapons, pickups, HUD); what it adds is only
 * this: an arena with no BSP. The world is the analytic function below (a floor plane, a barrier cylinder) plus the props (real meshes with their CE collision tags, below), swept by every
 * coll_trace through collision.c's extra hook, so the player, the actors, the projectiles and the camera all collide with it as with a level.
 *
 * PURGATORY: the arena has no end inside its barrier. Props are not placed by hand: the world is cut into FF_CELL cells and a cell's prop (or none) is a pure
 * function of (seed, cell, the host's kinds), so the same seed always builds the same arena and nothing is saved; every placed prop is drawn and solid all the time (the arena is placed inside a
 * budget of DRAWN triangles, FF_PROP_TRIS). Units are world units (1 wu = 3.05 m). The plane's floor is z = 0; a BSP arena's props stand on the level's floor (ff_prop_t.fz). */
#ifndef DCE_FIREFIGHT_H
#define DCE_FIREFIGHT_H

#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include "sh4zam/shz_sh4zam.h"
#include "outpost_props.h"
#include "firefight_nogo.h"   /* OUTPOST M2: a BSP arena's kill volumes and no-go cells */

#define FF_RADIUS 18.0f         /* PURGATORY's barrier: nobody leaves this circle (about 55 m, ten seconds of running); the arena table below has each arena's */
#define FF_CELL 3.0f            /* the prop grid */
#define FF_CLEAR_R 3.0f         /* no prop within this of the start */
#define FF_RING_R 5.0f          /* the weapon ring */
#define FF_RING_CLEAR 0.9f      /* no prop within this of a ring item */
#define FF_RING_INNER 12        /* the inner ring: 8 weapons, frag, plasma grenade, 2 health */
#define FF_RING_OUTER 8         /* the outer ring: one ammo box per weapon kind that has a magazine (ammo for the guns on the inner ring) */
#define FF_RING_ITEMS (FF_RING_INNER + FF_RING_OUTER)
#define FF_BARRIER_FADE 10.0f   /* the barrier's wall shows within this of the camera (her request 2026-10-26: "only needs to be visible within 5-10 wu of the camera"), per stretch of wall */
#define FF_BARRIER_FULL 5.0f    /* ... and is at full strength this close */

/* The arenas (user 2026-10-25): one table, the FIREFIGHT page's ARENA row. PURGATORY is the first arena (white floor, R 18); TERMINUS the second (a smaller, darker ruin). Everything an arena changes is here:
 * the barrier radius, the weapon ring and spawn circle radii, the prop mix (the cumulative thresholds out of 255 of crate, pillar, wall, the rest slab) and colours, the floor, rim and barrier tints, the gravity scale
 * (piece T2: 1.0 is the Halo constant) and whether wave 10 is MAYHEM (piece T3). DEPARTURE, not OpenCE. */
/* OUTPOST O6 (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST.md 3.4): six more flat arenas for the missions, rows 2..7, knobs only (no new asset); their props and cover are 70's (the host's kinds, as every
 * flat arena), DEAD LIGHT's night look too. The ARENA row reaches them as picks FF_PICK_FLAT2.. (after the real-level picks, so a saved HIGH SCORES pick keeps its meaning). */
enum { FF_ARENA_PURGATORY, FF_ARENA_TERMINUS, FF_ARENA_LANDFALL, FF_ARENA_SALT_PAN, FF_ARENA_KESTREL_YARD, FF_ARENA_VARGA_RING, FF_ARENA_LOW_CAIRN, FF_ARENA_DEAD_LIGHT, FF_ARENAS };
typedef struct {
    const char *name;
    float radius, ring_r, spawn_r;       /* barrier; weapon ring; the circle enemies appear on (waves) */
    uint8_t mix[3];                      /* crate < mix[0] <= pillar < mix[1] <= wall < mix[2] <= slab, of the cell's byte */
    float prop_tint;                     /* x the prop colours (1 = as PURGATORY's) */
    float floor_rgb[3], rim_rgb[3], barrier_rgb[3];
    float gravity_scale;                 /* OpenCE global_gravity (physics.c:287) x this */
    uint8_t mayhem;                      /* wave 10 is MAYHEM */
} ff_arena_t;
static const ff_arena_t ff_arenas[FF_ARENAS] = {
    { "PURGATORY", 18.0f, 5.0f, 14.0f, { 90, 150, 205 }, 1.0f, { 1.00f, 1.00f, 1.00f }, { 0.86f, 0.88f, 0.92f }, { 0.30f, 0.62f, 1.00f }, 1.0f, 0 },
    { "TERMINUS", 14.0f, 4.0f, 11.0f, { 55, 120, 200 }, 0.55f, { 0.22f, 0.26f, 0.34f }, { 0.04f, 0.05f, 0.08f }, { 1.00f, 0.35f, 0.45f }, 0.5f, 1 },
    /* O6: LANDFALL small (the first mission), SALT PAN wide and bare (long sight lines), KESTREL YARD walls and crates, VARGA RING pillars and a dark rust, LOW CAIRN rocks, DEAD LIGHT night */
    { "LANDFALL", 13.0f, 4.0f, 10.0f, { 170, 190, 220 }, 1.0f, { 0.86f, 0.80f, 0.66f }, { 0.62f, 0.56f, 0.44f }, { 0.40f, 0.80f, 1.00f }, 1.0f, 0 },
    { "SALT PAN", 18.0f, 5.0f, 14.0f, { 20, 40, 70 }, 1.0f, { 0.95f, 0.94f, 0.90f }, { 0.80f, 0.78f, 0.72f }, { 1.00f, 0.85f, 0.50f }, 1.0f, 0 },
    { "KESTREL YARD", 15.0f, 4.5f, 11.5f, { 100, 120, 230 }, 0.85f, { 0.55f, 0.52f, 0.50f }, { 0.35f, 0.30f, 0.28f }, { 1.00f, 0.60f, 0.25f }, 1.0f, 0 },
    { "VARGA RING", 16.0f, 4.5f, 12.5f, { 30, 200, 230 }, 0.70f, { 0.40f, 0.36f, 0.33f }, { 0.18f, 0.15f, 0.13f }, { 1.00f, 0.45f, 0.15f }, 1.0f, 0 },
    { "LOW CAIRN", 16.0f, 4.5f, 12.5f, { 60, 110, 140 }, 0.90f, { 0.66f, 0.60f, 0.52f }, { 0.45f, 0.40f, 0.34f }, { 0.80f, 0.90f, 1.00f }, 1.0f, 0 },
    { "DEAD LIGHT", 16.0f, 4.5f, 12.5f, { 90, 150, 205 }, 0.35f, { 0.06f, 0.07f, 0.09f }, { 0.02f, 0.02f, 0.03f }, { 0.35f, 0.55f, 0.35f }, 1.0f, 0 },
};
/* The music rule of an arena row (src/discography.h discog_fight_tag: TERMINUS adds No God Amongst Men from wave 8, every other row plays the side's song): O6's rows count as PURGATORY. */
static inline int ff_arena_music(int row) { return row == FF_ARENA_TERMINUS ? FF_ARENA_TERMINUS : FF_ARENA_PURGATORY; }

/* BSP arenas (69 ARENA; Halo: DCE DEPARTURE, not OpenCE): an arena may be a piece of a real level instead of the plane. One row per (host map, arena) in src/firefight_arenas.h,
 * baked by tools/assets/arena_bake.py against the level's collision BSP: the BSP to load, the barrier's centre and radius, and every spot the run places things on (the player
 * starts, the weapon ring in ff_ring_pos's order, the enemies' spawn spots, the vehicles' spawn spots and the drivers' positions). The level's own floor, walls, ramps and decks
 * are the BSP's (collision.c sweeps it before the extra hook); the analytic world keeps the barrier and the props. */
#define FFAR_STARTS 4
#define FFAR_SPAWNS 24
#define FFAR_VEHICLES 6
#define FFAR_DRIVE 12
/* OUTPOST M2 (her answer 2026-10-25: "Keep rooms. let there be multiple rooms for some maps. Arena can be a variety of sizes. Arena is mostly useful for open maps where we want to contain
 * players. If a map is really small already, no need to contain."). A row is an arena model of any size: `barrier` 1 for open ground (the four free-play arenas, the exteriors), 0 where the rooms'
 * walls contain the fight (radius is then the reach of the baked play area: every spot lies inside it, nothing stops a body there); `near_dm` the spawn minimum in decimetres ffsp_pick scales its
 * distances by (100 = FFSP_NEAR_WU 10 for the free-play four: scale exactly 1); `up_dm` where the floor trace starts, decimetres (barrier on: over the centre's floor, today's 25 wu; off: over the
 * nearest baked spot's floor, so a room's roof is no floor); `nogo` the level's own kill volumes in the area and the no-go cells over them (firefight_nogo.h; INDEX VAULT's shaft, c20 fall_killer3: "Fall = death,
 * like the campaign"): the player dies in one as the level's script kills him there (level.c firefight_kill_volumes), the bots keep their picks off the cells (ffa_set_nogo), no wall is added.
 * `contract` the OUTPOST MISSIONS contract the piece is baked for; pick FF_PICK_CONTRACT: no ARENA row (level_firefight_arenas and firefight_bsp_arena_find skip it until M3 hosts the contracts).
 * Memory: the new fields sit in the old padding after `arena` and the counts; the nogo pointer is the only new word (4 bytes a row on the SH-4). */
#define FF_PICK_CONTRACT 0xFF
/* SEALS (her request 2026-10-27: "Since areas are removed from the map BSP add the bolthead sealed doors or the simple energy shield style perimeter the open area waves have to block the door
 * off"; Halo: DCE DEPARTURE, no OpenCE counterpart). A run keeps the level's scenery but none of its machines (level.c firefight_bsp_scenery), so every doorway out of the play area is an open
 * hole. arena_bake.py find_seals puts a sealer on each render portal that leads out of it (door sized, upright, reached from area floor): an upright rectangle over the portal, centre c (x, y),
 * horizontal unit normal n, half width `half` along (-n.y, n.x), from z0 (the sill) to z1. Solid both ways for every sweep (ff_barrier_trace: bodies, bullets, grenades, sight lines), the
 * portal shut for the units' routes (level.c ai_portal_blocked), drawn as the barrier's glow (2 triangles, near the camera only); door_row >= 0: the level's own closed door of the .pl row
 * stands there instead (drawn in its bind pose, the glow is not). */
#define FF_SEALS_MAX 24
typedef struct {
    float c[2], n[2], half, z0, z1;
    int16_t portal;                      /* the BSP's render portal it shuts */
    int16_t door_row;                    /* the .pl row of the door drawn there, -1: the glow wall */
} ff_seal_t;
typedef struct {
    const char *map;                     /* the host map's id (map_info()->id): "b30", "c40" */
    uint8_t arena;                       /* FF_ARENA_PURGATORY / FF_ARENA_TERMINUS */
    uint8_t barrier;                     /* OUTPOST M2: 1 the barrier stands on radius, 0 none (the rooms' walls) */
    uint8_t near_dm;                     /* decimetres: no unit appears nearer a watcher (ffsp_pick's scale = near_dm / 100) */
    uint8_t up_dm;                       /* decimetres: the floor trace's start over its reference (see above) */
    const char *bsp;                     /* bsp/<name>.dcb */
    float centre[3], radius;             /* the barrier's axis (z: the start's floor) and radius */
    uint8_t start_count, ring_count, spawn_count, vehicle_count, drive_count;
    uint8_t contract;                    /* the OUTPOST MISSIONS contract (1 .. 27), 0 none */
    float starts[FFAR_STARTS][4];        /* x y z yaw */
    float ring[FF_RING_ITEMS][3];
    float spawns[FFAR_SPAWNS][3];
    float vehicles[FFAR_VEHICLES][4];    /* x y z yaw (towards the centre) */
    float drive[FFAR_DRIVE][3];
    const char *name;                    /* the ARENA row's name (BEACHHEAD, HIGH GROUND, ICEFALL, WHITEOUT), a contract piece's place (MESS HALL ...) */
    uint8_t pick;                        /* its index in the ARENA row (FF_PICKS), FF_PICK_CONTRACT: none (contract-only) */
    const ff_nogo_t *nogo;               /* the kill volumes and no-go cells (firefight_nogo.h), NULL none */
    uint8_t seal_count;                  /* SEALS: the doorways shut (see ff_seal_t), 0 none */
    const ff_seal_t *seal;
} ff_bsp_arena_t;
/* The spawn scale (1 exactly for near_dm 100) and the floor trace's lift in wu. */
static inline float ff_bsp_spawn_scale(const ff_bsp_arena_t *a) { return (float)a->near_dm / 100.0f; }
static inline float ff_bsp_ground_up(const ff_bsp_arena_t *a) { return (float)a->up_dm / 10.0f; }
/* A barrier-off piece's floor reference at (x, y): the floor of the nearest baked spot (the starts, then the ring, then the spawns; the first of equals), what arena_bake.py ground_ref assumes. */
static inline float ff_ground_ref(const ff_bsp_arena_t *a, float x, float y) {
    float best = 1e30f, z = a->centre[2];
    for (unsigned set = 0; set < 3; set++) {
        const unsigned n = set == 0 ? a->start_count : set == 1 ? a->ring_count : a->spawn_count;
        for (unsigned i = 0; i < n; i++) {
            const float *q = set == 0 ? a->starts[i] : set == 1 ? a->ring[i] : a->spawns[i];
            const float d = shz_vec2_distance_sqr(shz_vec2_init(q[0], q[1]), shz_vec2_init(x, y));
            if (d < best) { best = d; z = q[2]; }
        }
    }
    return z;
}
/* A barrier-off piece's play area at run time (OUTPOST M2): the bake's area cells are not kept (RAM), so a point counts as in the area when it lies within `reach` of a baked spot (the starts,
 * the ring, the spawns, the drive points: every one an area cell, the spawns spread over all of it). The props of a rooms piece stand only there (ff_prop_spot_ok, FF_ROOM_PROP_WU), not in
 * the next room or behind a wall inside the reach circle. */
#define FF_ROOM_PROP_WU 3.0f
static inline int ff_bsp_near_spot(const ff_bsp_arena_t *a, float x, float y, float reach) {
    const float r2 = reach * reach;
    const shz_vec2_t p = shz_vec2_init(x, y);
    for (unsigned i = 0; i < a->start_count; i++) if (shz_vec2_distance_sqr(shz_vec2_init(a->starts[i][0], a->starts[i][1]), p) <= r2) return 1;
    for (unsigned i = 0; i < a->ring_count; i++) if (shz_vec2_distance_sqr(shz_vec2_init(a->ring[i][0], a->ring[i][1]), p) <= r2) return 1;
    for (unsigned i = 0; i < a->spawn_count; i++) if (shz_vec2_distance_sqr(shz_vec2_init(a->spawns[i][0], a->spawns[i][1]), p) <= r2) return 1;
    for (unsigned i = 0; i < a->drive_count; i++) if (shz_vec2_distance_sqr(shz_vec2_init(a->drive[i][0], a->drive[i][1]), p) <= r2) return 1;
    return 0;
}
/* The ARENA row (menu.h MENU_FF_ARENAS, her 2nd playtest addendum 3 A): the two flat arenas, then the real-level ones; a host offers the flat two and its own BSP arenas. The rules
 * (barrier, ring, spawn circle, MAYHEM, music) of a BSP arena are its base arena's (ff_bsp_arena_t.arena), its gravity Halo's own (level.c). */
#define FF_PICK_FLAT2 6   /* O6: the picks of flat rows 2..7 (LANDFALL .. DEAD LIGHT) */
#define FF_PICK_H2 12     /* H2b (Halo: DCE DEPARTURE, docs/archive/multiplayer/H2B_WAR_GAMES.md): the Halo 2 war game arenas follow the flat picks; LOCKOUT is the first (a BSP of the host's folder, tools/assets/stage_h2_arena.py) */
#define FF_PICKS 16
/* A row of the ARENA row (free play), not a contract-only piece (OUTPOST M2). */
static inline int ff_bsp_arena_free_play(const ff_bsp_arena_t *a) { return a->pick < FF_PICKS && a->pick != FF_PICK_CONTRACT; }
static const char *const ff_pick_names[FF_PICKS] = { "PURGATORY", "TERMINUS", "BEACHHEAD", "HIGH GROUND", "ICEFALL", "WHITEOUT", "LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT", "LOCKOUT", "ZANZIBAR", "MIDSHIP", "IVORY TOWER" };
/* A pick's flat arena row, -1 for a real-level pick; and a flat row's pick. */
static inline int ff_pick_flat_row(int pick) { return pick == FF_ARENA_PURGATORY || pick == FF_ARENA_TERMINUS ? pick : pick >= FF_PICK_FLAT2 && pick < FF_PICK_FLAT2 + FF_ARENAS - 2 ? pick - FF_PICK_FLAT2 + 2 : -1; }
static inline int ff_row_pick(int row) { return row < 2 ? row : row < FF_ARENAS ? row - 2 + FF_PICK_FLAT2 : FF_ARENA_PURGATORY; }
#define FF_NO_GROUND (-1e30f)
typedef float (*ff_ground_fn)(float x, float y, float *normal_z);   /* the floor z under (x, y) (and its normal's z), FF_NO_GROUND when there is none */

/* ---- the props (P70, Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight) ----
 * Every prop is a real mesh of the host map (level.c firefight_load_prop_models: a table of CE scenery / device models per host, each with its OpenCE collision tag in the map's
 * objcoll.pak) and its collision is that tag (objcoll_trace, physics/collision_models.c), not a box. The kinds are slots 1 .. FF_KINDS_MAX - 1 of ff_world_t.kind (0 is "none"); a slot
 * whose model or collision tag is missing stays invalid and is never placed, so there is no primitive to draw and nothing invisible to hit. The whole arena is placed once
 * (ff_props_place: the cell hash of the seed, pruned for overlap, for the heavy kinds and for the arena's drawn triangle budget); ff_props_update then makes every one of them LIVE (drawn
 * and solid) for the whole run: no live set, no pop-in (her ruling 2026-10-26, b2: "props pop in"), and a prop is solid exactly when it is drawn. */
#define FF_KINDS_MAX 16
#define FF_PROP_NONE 0
#define FF_PROP_KINDS FF_KINDS_MAX

typedef struct {
    uint8_t valid;
    uint8_t heavy;        /* at most FF_HEAVY_MAX of these in an arena (a 1000 triangle generator, the uplink) */
    uint8_t weight;       /* the share of a cell's pick, of the valid kinds' sum */
    uint16_t tris;        /* the triangles of the tier an arena DRAWS (level.c: the loaded blob's far geometry, models_a.pak's arena cut where the prop has one), what the placement budget counts */
    float hx, hy, h;      /* half extents of the model's bind box (model space, x then y) and its height */
    float cx, cy, z0;     /* the box centre relative to the model origin, and the model's lowest z */
    float roll;           /* radians about the model's x axis, applied before the yaw (a wreck on its side); hx, hy, h, cx, cy, z0 are already of the rolled box */
    uint8_t box_only;     /* no OpenCE collision tag: a ray meets the box too (a vehicle wreck) */
    uint8_t cover;        /* low, cheap cover (the loader sets it from the model: FF_COVER_*): 69's cover posts (ff_cover_place) use only these kinds */
    uint8_t cls;          /* OPC_*: what the model is (outpost_prop_class), what an OUTPOST arena profile weighs */
    uint8_t oct_ok;       /* oct[] is set (level.c, from the drawn mesh); 0: the bind box's octagon (ff_kind_shape) */
    float oct[8];         /* the body shape: the drawn mesh's extent from the box centre along 0, 45, .. 315 degrees (model x, y), see ff_kind_shape */
} ff_kind_t;

typedef struct {
    uint8_t kind;         /* 0 none, else the slot in ff_world_t.kind */
    uint8_t live;         /* drawn and solid now */
    int16_t inst;         /* its objcoll instance (level.c), -1 none */
    float x, y;           /* the bind box centre */
    float yaw;            /* radians, any angle: the collision tag turns with the mesh */
    float hx, hy;         /* half extents of the turned footprint (the axis aligned bound), what clearances read */
    float h;              /* height above the floor */
    float fz;             /* the floor z under its centre (ff_floor_at, set at placement): the plane 0, a BSP arena's level floor; every height test is measured from it */
} ff_prop_t;

#define FF_COVER_TRIS 380       /* a cover kind has at most this many triangles ... */
#define FF_COVER_H_MIN 0.5f     /* ... and stands this high (wu): waist to shoulder of the Chief behind it */
#define FF_COVER_H_MAX 1.3f
/* Low, cheap, standing and not a heavy kind or a vehicle: what 69's cover posts may use. */
static inline int ff_kind_is_cover(unsigned tris, int heavy, int wreck, float h) { return !heavy && !wreck && tris <= FF_COVER_TRIS && h >= FF_COVER_H_MIN && h <= FF_COVER_H_MAX; }
#define FF_PROPS_ALL 128        /* every prop of the arena, all of them live (level.c adds this many placement slots in a run) */
#define FF_HEAVY_MAX 2
#define FF_SCATTER_SHARE 80u    /* of 256: the cells that hold a scatter prop (100 before 69's cover posts; 70, 2026-10-25) */
#define FF_PROP_TRIS 4500u      /* the DRAWN triangles of all the arena's props together (ff_kind_t.tris): ff_props_place stops placing scatter props there (every prop is drawn, always) */
/* The body the props are kept apart for (COLL_RADIUS, level.c asserts it) and the least gap between two props, or a prop and the barrier wall: wider than a body (2 x 0.2 + 0.1), so a body
 * either walks through a gap or never fits into it; it can never stand inside two props' grown shapes at once (her b2 report: stuck between props). */
#define FF_BODY_R 0.2f
#define FF_PROP_GAP (2.0f * FF_BODY_R + 0.1f)

typedef struct {
    uint32_t seed;
    ff_kind_t kind[FF_KINDS_MAX];
    ff_prop_t prop[FF_PROPS_ALL];
    unsigned count;                 /* placed (ff_props_place) */
    unsigned cover_count;           /* of them the cover posts' (ff_cover_place: the first cover_count) */
    unsigned live_count, live_tris; /* ff_props_update: every placed prop, and their drawn triangles */
    int placed, chosen;
    uint8_t skip_props;             /* level.c: ff_trace leaves the props out (the unstick sweep: firefight_unstick already chose a way out of them) */
    const ff_arena_t *arena;        /* NULL: PURGATORY (a zeroed world, the host tests) */
    const outpost_prop_profile_t *prof;   /* an OUTPOST arena's prop mix (outpost_props.h), NULL: the FIREFIGHT mix */
    uint8_t prof_mix;                     /* ff_props_place: the profile's class weights are in wt[] and used (else the host's own) */
    uint8_t prof_cover;                   /* ... and they leave at least one cover kind (else the cover posts use the host's weights) */
    uint16_t wt[FF_KINDS_MAX];
    const ff_bsp_arena_t *bsp;      /* a BSP arena (level.c loads its BSP), NULL: the plane round the origin */
    ff_ground_fn ground;            /* with bsp: the level's floor (level.c, a down trace) */
} ff_world_t;
static inline const ff_arena_t *ff_arena_of(const ff_world_t *w) { return w->arena ? w->arena : &ff_arenas[FF_ARENA_PURGATORY]; }
/* The barrier's axis and radius: a BSP arena's own, else the origin and the arena table's. A barrier-off piece (OUTPOST M2) keeps its radius as the reach of its play area, with no wall on it. */
static inline float ff_radius(const ff_world_t *w) { return w->bsp ? w->bsp->radius : ff_arena_of(w)->radius; }
static inline int ff_barrier_on(const ff_world_t *w) { return !w->bsp || w->bsp->barrier; }
static inline float ff_origin_x(const ff_world_t *w) { return w->bsp ? w->bsp->centre[0] : 0.0f; }
static inline float ff_origin_y(const ff_world_t *w) { return w->bsp ? w->bsp->centre[1] : 0.0f; }


/* One avalanche of (seed, cx, cy): a 32 bit hash with no state. */
static inline uint32_t ff_hash(uint32_t seed, int32_t cx, int32_t cy) {
    uint32_t h = seed ^ 0x9e3779b9u;
    h ^= (uint32_t)cx * 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u;
    h ^= (uint32_t)cy * 0x27d4eb2fu; h ^= h >> 15; h *= 0x165667b1u;
    h ^= h >> 16;
    return h;
}

/* The ring item i (0 .. FF_RING_ITEMS - 1) on the floor: x, y. Evenly spaced, the first at angle 0. */
static inline void ff_ring_pos(unsigned i, float ring_r, float out[2]) {
    const int outer = i >= FF_RING_INNER;   /* the ammo ring: 1.6 wu further out, a half step round so a box sits between two inner items */
    const float a = outer ? ((float)(i - FF_RING_INNER) + 0.5f) * (6.2831853f / (float)FF_RING_OUTER) : (float)i * (6.2831853f / (float)FF_RING_INNER);
    const float r = outer ? ring_r + 1.6f : ring_r;
    const shz_sincos_t sc = shz_sincosf(a);
    out[0] = r * sc.cos;
    out[1] = r * sc.sin;
}

/* The ring item i's spot of this world: a BSP arena's baked one, else ff_ring_pos round the origin. */
static inline void ff_ring_spot(const ff_world_t *w, unsigned i, float out[3]) {
    if (w->bsp && i < w->bsp->ring_count) { out[0] = w->bsp->ring[i][0]; out[1] = w->bsp->ring[i][1]; out[2] = w->bsp->ring[i][2]; return; }
    ff_ring_pos(i, ff_arena_of(w)->ring_r, out);
    out[2] = 0.0f;
}

static inline int ff_prop_spot_ok(const ff_world_t *w, ff_prop_t *pp);
static inline float ff_floor_at(const ff_world_t *w, float x, float y);

#define FF_COVER_POSTS 8u
#define FF_COVER_POSTS_MAX 12u
/* A kind's pick weight: the host's, or under an OUTPOST profile the profile's class multiple of it (ff_props_place decides whether the profile fits the host's kinds). */
static inline unsigned ff_kind_wt(const ff_world_t *w, unsigned k) { return w->prof_mix ? w->wt[k] : w->kind[k].weight; }
static inline unsigned ff_scatter_share(const ff_world_t *w) { return w->prof ? w->prof->share : FF_SCATTER_SHARE; }
static inline unsigned ff_cover_posts(const ff_world_t *w) { if (!w->prof) return FF_COVER_POSTS; return w->prof->posts < FF_COVER_POSTS_MAX ? w->prof->posts : FF_COVER_POSTS_MAX; }

/* The prop of cell (cx, cy), or kind NONE: a pure function of (seed, cell, the valid kinds). The jitter keeps a prop's centre inside its own cell; ff_props_place prunes the overlaps. */
static inline ff_prop_t ff_cell_prop(const ff_world_t *w, int32_t cx, int32_t cy) {
    ff_prop_t p;
    p.kind = FF_PROP_NONE; p.live = 0; p.inst = -1; p.x = p.y = p.yaw = p.hx = p.hy = p.h = p.fz = 0.0f;
    unsigned total = 0;
    for (unsigned k = 1; k < FF_KINDS_MAX; k++) if (w->kind[k].valid) total += ff_kind_wt(w, k);
    if (!total) return p;
    const uint32_t h = ff_hash(w->seed, cx, cy), h2 = ff_hash(w->seed ^ 0xa3c59ac3u, cx, cy);
    if ((h & 0xffu) >= ff_scatter_share(w)) return p;         /* about 31 % of the cells hold a prop (39 % before the cover posts: 70) */
    unsigned pick = (((h >> 8) & 0xffu) * total) >> 8;
    unsigned kind = 0;
    for (unsigned k = 1; k < FF_KINDS_MAX; k++) {
        if (!w->kind[k].valid || !ff_kind_wt(w, k)) continue;
        kind = k;
        if (pick < ff_kind_wt(w, k)) break;
        pick -= ff_kind_wt(w, k);
    }
    const ff_kind_t *kd = &w->kind[kind];
    const float jx = (float)((h >> 16) & 0xffu) * (1.0f / 255.0f), jy = (float)((h >> 24) & 0xffu) * (1.0f / 255.0f);
    p.x = ((float)cx + 0.15f + 0.7f * jx) * FF_CELL;
    p.y = ((float)cy + 0.15f + 0.7f * jy) * FF_CELL;
    p.yaw = (float)(h2 & 0xffffu) * (6.2831853f / 65536.0f);
    const shz_sincos_t sc = shz_sincosf(p.yaw);
    const float ac = shz_fabsf(sc.cos), as = shz_fabsf(sc.sin);
    p.hx = shz_vec2_dot(shz_vec2_init(ac, as), shz_vec2_init(kd->hx, kd->hy));
    p.hy = shz_vec2_dot(shz_vec2_init(as, ac), shz_vec2_init(kd->hx, kd->hy));
    p.h = kd->h;
    p.kind = (uint8_t)kind;
    if (!ff_prop_spot_ok(w, &p)) p.kind = FF_PROP_NONE;
    return p;
}

/* Where a prop may stand (the cells' and the cover posts' rule): clear of the start and of the ring spots, the footprint inside the barrier with a metre to spare and, on a BSP arena,
 * on a walkable floor flat to 0.35 wu. p's x, y, hx, hy are set. */
static inline int ff_prop_spot_ok(const ff_world_t *w, ff_prop_t *pp) {
    ff_prop_t p = *pp;
    const float cl = FF_CLEAR_R + (p.hx > p.hy ? p.hx : p.hy);
    const float sx = w->bsp ? w->bsp->starts[0][0] : 0.0f, sy = w->bsp ? w->bsp->starts[0][1] : 0.0f;   /* the start */
    if (shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(sx, sy)) < cl * cl) return 0;
    for (unsigned i = 0; i < FF_RING_ITEMS; i++) {
        float r[3];
        ff_ring_spot(w, i, r);
        const float c = FF_RING_CLEAR + (p.hx > p.hy ? p.hx : p.hy);
        if (shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(r[0], r[1])) < c * c) return 0;
    }
    const float far_a = 1.0f + (p.hx > p.hy ? p.hx : p.hy), far_b = FF_PROP_GAP + shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(p.hx, p.hy)));   /* b2 stuck fix: the footprint's corner too stays a body's gap off the wall */
    const float edge = ff_radius(w) - (far_a > far_b ? far_a : far_b);   /* the whole footprint inside the barrier, a metre to spare */
    if (edge < 0.0f || shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(ff_origin_x(w), ff_origin_y(w))) > edge * edge) return 0;
    if (w->bsp && !w->bsp->barrier && !ff_bsp_near_spot(w->bsp, p.x, p.y, FF_ROOM_PROP_WU)) return 0;   /* OUTPOST M2: a rooms piece keeps its props in the play area */
    if (w->bsp && w->ground) {   /* a BSP arena: the footprint's floor must be there, walkable (normal z 0.8, about 37 degrees) and flat to 0.35 wu (no prop on a ramp, a ledge or a deck's edge) */
        float lo = 1e30f, hi = -1e30f;
        for (int k = 0; k < 5; k++) {
            const float qx = p.x + (k == 1 ? p.hx : k == 2 ? -p.hx : 0.0f), qy = p.y + (k == 3 ? p.hy : k == 4 ? -p.hy : 0.0f);
            float nz = 0.0f;
            const float z = w->ground(qx, qy, &nz);
            if (z == FF_NO_GROUND || nz < 0.8f) return 0;
            lo = z < lo ? z : lo;
            hi = z > hi ? z : hi;
        }
        if (hi - lo > 0.35f) return 0;
    }
    return 1;
}

/* Cover posts (69, her second playtest item 20: "need more cover points"; Halo: DCE DEPARTURE, not OpenCE): FF_COVER_POSTS short walls round the arena, each 2 or 3 props of ONE low, cheap
 * kind (ff_kind_t.cover, 70's loader) side by side along the tangent, the ends bent away from the centre, so a body behind a post is hidden from the middle and from either side. The posts
 * stand at FF_COVER_R0 .. FF_COVER_R1 of the radius, evenly round with a seeded turn and a seeded jitter; each prop passes the cells' rule (ff_prop_spot_ok: the start, the ring, the
 * barrier, a BSP arena's floor) and the overlap rule, a prop that does not is left out (a post may have fewer). Placed before the cell scatter, so the scatter fills round them.
 * Deterministic in (seed, kinds). Every post is drawn and solid, like every prop. The props of one post TOUCH (FF_COVER_GAP 0, one wall: b2 stuck fix, the old 0.12 wu slot was narrower
 * than a body and two grown boxes overlapped in it); a post with a missing prop keeps a body's gap (FF_PROP_GAP) or more between the ones left (ff_post_clashes). */
#define FF_COVER_R0 0.45f
#define FF_COVER_R1 0.75f
#define FF_COVER_GAP 0.0f       /* wu between two props of a post: they touch */
#define FF_COVER_BEND 0.35f     /* wu: a post's end props stand this much further out than its middle */
#define FF_COVER_TRIS_SHARE 0.6f   /* the cover posts take at most this share of FF_PROP_TRIS (a post that would pass it is left out whole); the scatter gets the rest */
/* The gap between two props' footprints (their turned bind boxes): the separating axis test over the four box axes, so a lower bound of the true distance (exact for two boxes) and at
 * most 0 when they overlap. Pure arithmetic, deterministic. */
static inline float ff_prop_gap(const ff_world_t *w, const ff_prop_t *a, const ff_prop_t *b) {
    const ff_kind_t *ka = &w->kind[a->kind], *kb = &w->kind[b->kind];
    const shz_sincos_t sa = shz_sincosf(a->yaw), sb = shz_sincosf(b->yaw);
    const float ax[2][2] = { { sa.cos, sa.sin }, { -sa.sin, sa.cos } }, bx[2][2] = { { sb.cos, sb.sin }, { -sb.sin, sb.cos } };   /* each box's local x and y axes in the world */
    const float dx = b->x - a->x, dy = b->y - a->y;
    float gap = -1e30f;
    for (int i = 0; i < 4; i++) {
        const float *n = i < 2 ? ax[i] : bx[i - 2];
        const float ra = ka->hx * shz_fabsf(shz_vec2_dot(shz_vec2_init(n[0], n[1]), shz_vec2_init(ax[0][0], ax[0][1]))) + ka->hy * shz_fabsf(shz_vec2_dot(shz_vec2_init(n[0], n[1]), shz_vec2_init(ax[1][0], ax[1][1])));
        const float rb = kb->hx * shz_fabsf(shz_vec2_dot(shz_vec2_init(n[0], n[1]), shz_vec2_init(bx[0][0], bx[0][1]))) + kb->hy * shz_fabsf(shz_vec2_dot(shz_vec2_init(n[0], n[1]), shz_vec2_init(bx[1][0], bx[1][1])));
        const float g = shz_fabsf(shz_vec2_dot(shz_vec2_init(dx, dy), shz_vec2_init(n[0], n[1]))) - ra - rb;
        if (g > gap) gap = g;
    }
    return gap;
}
/* The overlap rule of the scatter (and of a post against everything placed before it): no prop closer than FF_PROP_GAP to another (b2 stuck fix: a gap is wide enough for a body,
 * or there is none). */
static inline int ff_prop_clashes_upto(const ff_world_t *w, const ff_prop_t *p, unsigned upto) {
    for (unsigned i = 0; i < upto && i < w->count; i++) if (ff_prop_gap(w, p, &w->prop[i]) < FF_PROP_GAP) return 1;
    return 0;
}
static inline int ff_prop_clashes(const ff_world_t *w, const ff_prop_t *p) { return ff_prop_clashes_upto(w, p, w->count); }
/* A post's prop (slot i of its n) against the post's props placed so far (array indices first.., their slots in slot[]): its neighbour slot i - 1 may touch it (no overlap), a prop further
 * along the post with every slot between them placed is walled off by those, any other pair keeps FF_PROP_GAP. */
static inline int ff_post_clashes(const ff_world_t *w, const ff_prop_t *p, unsigned first, const uint8_t *slot, unsigned i, const uint8_t *placed) {
    for (unsigned j = first; j < w->count; j++) {
        const unsigned s = slot[j - first];
        const float g = ff_prop_gap(w, p, &w->prop[j]);
        if (s + 1u == i) { if (g < -1e-3f) return 1; continue; }
        int filled = 1;
        for (unsigned k = s + 1u; k < i; k++) filled &= placed[k];
        if (filled) { if (g < -1e-3f) return 1; continue; }
        if (g < FF_PROP_GAP) return 1;
    }
    return 0;
}
/* A cover kind's weight: the host's (a zero counts 1, as before), or under a profile the profile's, where 0 means never. */
static inline unsigned ff_cover_wt(const ff_world_t *w, unsigned k) { if (!w->prof_cover) return w->kind[k].weight ? w->kind[k].weight : 1u; return w->wt[k]; }
static inline unsigned ff_cover_place(ff_world_t *w) {
    unsigned total = 0, made = 0;
    for (unsigned k = 1; k < FF_KINDS_MAX; k++) if (w->kind[k].valid && w->kind[k].cover) total += ff_cover_wt(w, k);
    if (!total) return 0;
    const float R = ff_radius(w), ox = ff_origin_x(w), oy = ff_origin_y(w);
    const uint32_t turn = ff_hash(w->seed ^ 0xc0fe1234u, 0, 0);
    const float base = (float)(turn & 0xffffu) * (6.2831853f / 65536.0f);
    const unsigned posts = ff_cover_posts(w);
    unsigned tris = 0;
    for (unsigned q = 0; q < 16u; q++) {   /* b2: the posts in bit reversed order (0, 8, 4, 12, ..), so the drawn triangle share below leaves out posts spread round the ring, not the last arc */
        const unsigned post = ((q & 1u) << 3) | ((q & 2u) << 1) | ((q & 4u) >> 1) | ((q & 8u) >> 3);
        if (post >= posts) continue;
        const uint32_t h = ff_hash(w->seed ^ 0xc0fe1234u, (int32_t)post + 1, 7);
        unsigned pick = (((h >> 8) & 0xffu) * total) >> 8, kind = 0;
        for (unsigned k = 1; k < FF_KINDS_MAX; k++) {
            if (!w->kind[k].valid || !w->kind[k].cover || !ff_cover_wt(w, k)) continue;
            kind = k;
            const unsigned wt = ff_cover_wt(w, k);
            if (pick < wt) break;
            pick -= wt;
        }
        const ff_kind_t *kd = &w->kind[kind];
        const float a = base + (float)post * (6.2831853f / (float)posts) + ((float)((h >> 16) & 0xffu) * (1.0f / 255.0f) - 0.5f) * 0.5f;
        const float r = R * (FF_COVER_R0 + (FF_COVER_R1 - FF_COVER_R0) * (float)((h >> 24) & 0xffu) * (1.0f / 255.0f));
        const shz_sincos_t sc = shz_sincosf(a);
        const float tx = -sc.sin, ty = sc.cos;                       /* the tangent: the post's length */
        const unsigned n = 2u + (h & 1u);                            /* 2 or 3 props */
        const float half_long = kd->hx > kd->hy ? kd->hx : kd->hy;
        const float yaw = shz_atan2f(ty, tx) + (kd->hx >= kd->hy ? 0.0f : 1.5707963f);   /* the model's long side along the tangent */
        const shz_sincos_t ys = shz_sincosf(yaw);
        const float ac = shz_fabsf(ys.cos), as = shz_fabsf(ys.sin);
        if ((float)(tris + n * kd->tris) > (float)FF_PROP_TRIS * FF_COVER_TRIS_SHARE) continue;   /* the posts' share of the drawn triangle budget: a whole post or none */
        const unsigned first = w->count;
        uint8_t slot[3] = { 0, 0, 0 }, placed[3] = { 0, 0, 0 };
        for (unsigned i = 0; i < n; i++) {
            const float along = ((float)i - 0.5f * (float)(n - 1)) * (2.0f * half_long + FF_COVER_GAP);
            const float out = (i == 0 || i + 1 == n) && n > 1 ? FF_COVER_BEND : 0.0f;
            ff_prop_t p;
            p.kind = (uint8_t)kind; p.live = 0; p.inst = -1;
            p.x = ox + (r + out) * sc.cos + along * tx;
            p.y = oy + (r + out) * sc.sin + along * ty;
            p.yaw = yaw;
            p.hx = shz_vec2_dot(shz_vec2_init(ac, as), shz_vec2_init(kd->hx, kd->hy));
            p.hy = shz_vec2_dot(shz_vec2_init(as, ac), shz_vec2_init(kd->hx, kd->hy));
            p.h = kd->h;
            p.fz = 0.0f;
            if (w->count >= FF_PROPS_ALL || !ff_prop_spot_ok(w, &p) || ff_prop_clashes_upto(w, &p, first) || ff_post_clashes(w, &p, first, slot, i, placed)) continue;
            p.fz = ff_floor_at(w, p.x, p.y);
            slot[w->count - first] = (uint8_t)i; placed[i] = 1;
            w->prop[w->count++] = p;
            tris += kd->tris;
            made++;
        }
    }
    return made;
}

/* Places every prop of the arena, once the kinds are known (level.c, after the models are loaded): the cells inside the barrier, row by row, so the first of two overlapping props wins
 * (their footprints' circles); at most FF_HEAVY_MAX heavy ones. Deterministic in (seed, kinds). Nothing is live yet. */
static inline void ff_profile_mix(ff_world_t *w) {
    unsigned sum = 0, cover = 0;
    w->prof_mix = 0; w->prof_cover = 0;
    if (!w->prof) return;
    for (unsigned k = 1; k < FF_KINDS_MAX; k++) {
        w->wt[k] = (uint16_t)(w->kind[k].valid ? outpost_prop_weight(w->prof, w->kind[k].weight, w->kind[k].cls) : 0u);
        sum += w->wt[k];
        cover += w->kind[k].cover ? w->wt[k] : 0u;
    }
    w->prof_mix = sum != 0; w->prof_cover = (uint8_t)(sum != 0 && cover != 0);   /* a host with no kind of the arena's classes keeps its own weights (the share and the posts still apply) */
}
static inline void ff_props_place(ff_world_t *w) {
    const int32_t n = (int32_t)shz_ceilf(ff_radius(w) / FF_CELL) + 1;
    const int32_t ox = (int32_t)shz_floorf(ff_origin_x(w) / FF_CELL), oy = (int32_t)shz_floorf(ff_origin_y(w) / FF_CELL);   /* the cells round the barrier's axis */
    unsigned heavy = 0;
    w->count = 0; w->live_count = w->live_tris = 0; w->chosen = 0;
    ff_profile_mix(w);   /* OUTPOST: the class weights of the arena, when they fit this host's kinds */
    w->cover_count = ff_cover_place(w);   /* 69: the cover posts first, the scatter round them */
    unsigned tris = 0;
    for (unsigned i = 0; i < w->count; i++) tris += w->kind[w->prop[i].kind].tris;
    for (int32_t cy = oy - n; cy <= oy + n; cy++)
        for (int32_t cx = ox - n; cx <= ox + n; cx++) {
            ff_prop_t p = ff_cell_prop(w, cx, cy);
            if (p.kind == FF_PROP_NONE || w->count >= FF_PROPS_ALL) continue;
            if (w->kind[p.kind].heavy && heavy >= FF_HEAVY_MAX) continue;
            if (ff_prop_clashes(w, &p)) continue;
            heavy += w->kind[p.kind].heavy != 0;
            p.fz = ff_floor_at(w, p.x, p.y);
            tris += w->kind[p.kind].tris;
            w->prop[w->count++] = p;
        }
    /* The drawn triangle budget (no pop-in: every prop is drawn, so the arena itself is what fits): while the sum passes FF_PROP_TRIS, the scatter prop with the highest thinning hash
     * goes (spread over the whole arena, not the last rows; the cover posts stay). Deterministic in (seed, kinds). */
    while (tris > FF_PROP_TRIS && w->count > w->cover_count) {
        unsigned drop = w->cover_count;
        uint32_t worst = 0;
        for (unsigned i = w->cover_count; i < w->count; i++) {
            const uint32_t k = ff_hash(w->seed ^ 0x5bd1e995u, (int32_t)shz_floorf(w->prop[i].x / FF_CELL), (int32_t)shz_floorf(w->prop[i].y / FF_CELL));
            if (i == w->cover_count || k > worst) { worst = k; drop = i; }
        }
        tris -= w->kind[w->prop[drop].kind].tris;
        for (unsigned i = drop; i + 1 < w->count; i++) w->prop[i] = w->prop[i + 1];
        w->count--;
    }
    w->placed = 1;
}

/* Every placed prop is live (drawn and solid) for the whole run: the first call after ff_props_place turns them all on and returns 1 (the caller, level.c, shows the objcoll instances),
 * later calls change nothing (0). No live set any more (b2: props popped in at its edge, and a prop that was not live was neither drawn nor solid). (px, py) are not read. */
static inline int ff_props_update(ff_world_t *w, float px, float py) {
    (void)px; (void)py;
    if (!w->placed || w->chosen) return 0;
    unsigned tris = 0;
    int changed = 0;
    for (unsigned i = 0; i < w->count; i++) {
        ff_prop_t *p = &w->prop[i];
        tris += w->kind[p->kind].tris;
        if (!p->live) { p->live = 1; changed = 1; }
    }
    w->live_count = w->count; w->live_tris = tris;
    w->chosen = 1;
    return changed;
}


/* ---- the sweep (collision.c coll_extra_fn) ---- */
typedef struct { float fraction; float normal[3]; } ff_hit_t;

/* A point a -> b against the box [lo, hi] (the slab method). Returns 1 and the entry fraction in (0, 1) with the face normal when the segment enters it
 * from outside; a segment that starts inside, or never gets in, is a miss (the body is then free to leave, as coll_trace treats a start in solid). */
static inline int ff_ray_box(const float a[3], const float b[3], const float lo[3], const float hi[3], ff_hit_t *hit) {
    float t0 = 0.0f, t1 = 1.0f, nrm[3] = { 0, 0, 0 };
    int inside = 1;
    for (int i = 0; i < 3; i++) {
        const float d = b[i] - a[i];
        if (a[i] <= lo[i] || a[i] >= hi[i]) inside = 0;
        if (shz_fabsf(d) < 1e-9f) {
            if (a[i] <= lo[i] || a[i] >= hi[i]) return 0;
            continue;
        }
        float ta = (lo[i] - a[i]) / d, tb = (hi[i] - a[i]) / d, sign = -1.0f;
        if (ta > tb) { const float s = ta; ta = tb; tb = s; sign = 1.0f; }
        if (ta > t0) { t0 = ta; nrm[0] = nrm[1] = nrm[2] = 0.0f; nrm[i] = sign; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    if (inside || t0 <= 0.0f || t0 >= 1.0f) return 0;
    hit->fraction = t0;
    hit->normal[0] = nrm[0]; hit->normal[1] = nrm[1]; hit->normal[2] = nrm[2];
    return 1;
}

/* A segment a -> b against the box [lo, hi] for a body: like ff_ray_box, but a body that touches a face and moves into it is stopped at once (fraction 0) instead of slipping in, and a body that is
 * already inside (a prop that came up round it, a spawn on one) may only move out: motion that goes deeper along the nearest face is stopped, motion that leaves is free. Without this a mover that
 * stops a hair inside a face creeps through a solid a little each step (measured on the CE collision tags in the fallback mover: tests/firefight_props_collide_test.c). */
static inline int ff_box_sweep(const float a[3], const float b[3], const float lo[3], const float hi[3], ff_hit_t *hit) {
    const float eps = 1e-4f;
    int inside = 1;
    for (int i = 0; i < 3; i++) if (!(a[i] > lo[i] + eps && a[i] < hi[i] - eps)) inside = 0;
    if (inside) {
        float best = 1e30f, n[3] = { 0, 0, 0 };
        for (int i = 0; i < 3; i++) {
            const float dl = a[i] - lo[i], dh = hi[i] - a[i];
            if (dl < best) { best = dl; n[0] = n[1] = n[2] = 0.0f; n[i] = -1.0f; }
            if (dh < best) { best = dh; n[0] = n[1] = n[2] = 0.0f; n[i] = 1.0f; }
        }
        {
            const float mx = b[0] - a[0], my = b[1] - a[1], mz = b[2] - a[2];
            if (shz_dot6f(mx, my, mz, n[0], n[1], n[2]) >= -(1e-6f + 2e-3f * shz_sqrtf(shz_mag_sqr3f(mx, my, mz)))) return 0;   /* leaving, or sliding along the face: free */
        }
        hit->fraction = 0.0f; hit->normal[0] = n[0]; hit->normal[1] = n[1]; hit->normal[2] = n[2];
        return 1;
    }
    float t0 = -1e9f, t1 = 1.0f, nrm[3] = { 0, 0, 0 };
    for (int i = 0; i < 3; i++) {
        const float d = b[i] - a[i];
        if (shz_fabsf(d) < 1e-9f) {
            if (a[i] <= lo[i] + eps || a[i] >= hi[i] - eps) return 0;   /* beside the box and not moving across it */
            continue;
        }
        float ta = (lo[i] - a[i]) / d, tb = (hi[i] - a[i]) / d, sign = -1.0f;
        if (ta > tb) { const float s = ta; ta = tb; tb = s; sign = 1.0f; }
        if (ta > t0) { t0 = ta; nrm[0] = nrm[1] = nrm[2] = 0.0f; nrm[i] = sign; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    if (t1 <= 0.0f || t0 >= 1.0f) return 0;   /* behind it, or short of it */
    hit->fraction = t0 > 0.0f ? t0 : 0.0f;
    hit->normal[0] = nrm[0]; hit->normal[1] = nrm[1]; hit->normal[2] = nrm[2];
    return 1;
}

#define FF_PROP_RAY_R 0.1f   /* a trace thinner than this (a bullet, a sight line) is a ray: level.c asks the prop's CE collision tag (a box_only kind, a vehicle wreck, has none: its box); a body (the player, an actor, a grenade, the camera) hits the body shape below */

/* The body shape of a prop (b2 stuck fix, her report 2026-10-26: stuck short of a round rock; Halo: DCE DEPARTURE). OpenCE moves a biped's pill against the scenery's own collision model
 * (units/bipeds.c -> physics/collisions.c collision_move_pill); the flat arenas' fallback mover cannot (it creeps through a CE tag it stopped a hair inside of,
 * tests/firefight_props_collide_test.c), so a body meets a convex stand-in. It was the bind box grown by 0.2 with sharp corners: a round rock became a square wall with invisible corners
 * up to 0.4 x its half width out on the diagonals. Now it is an OCTAGON: the drawn mesh's own extent from the box centre along the 8 directions 0, 45, .. 315 degrees (level.c measures
 * it from the cut's vertices, ff_kind_t.oct), the intersection of 4 slabs, each grown by the body radius only. Its corners are 22.5 degrees: a grown corner sticks out at most 8 % of the
 * grown radius past the true rounded outline (0.07 wu for a 1.2 wu wide rock; the sharp grown box: 41 %, 0.33 wu). A kind with no measured octagon (the host tests) uses its bind box's: the box with its corners cut at 45 degrees. */
#define FF_SIN45 0.70710678f
static const float ff_oct_dir[4][2] = { { 1.0f, 0.0f }, { FF_SIN45, FF_SIN45 }, { 0.0f, 1.0f }, { -FF_SIN45, FF_SIN45 } };   /* slab k: along +dir its extent is e[k], along -dir e[k + 4] */
static inline void ff_kind_shape(const ff_kind_t *kd, float e[8]) {
    if (kd->oct_ok) { for (int k = 0; k < 8; k++) e[k] = kd->oct[k]; return; }
    const float d = (kd->hx + kd->hy) * FF_SIN45;
    e[0] = e[4] = kd->hx; e[2] = e[6] = kd->hy; e[1] = e[3] = e[5] = e[7] = d;
}
/* The world point (x, y) into the prop's frame (the bind box centre, the yaw undone). */
static inline void ff_prop_local(const ff_prop_t *p, shz_sincos_t sc, float x, float y, float l[2]) {
    const float ax = x - p->x, ay = y - p->y;
    l[0] = shz_vec2_dot(shz_vec2_init(sc.cos, sc.sin), shz_vec2_init(ax, ay)); l[1] = -sc.sin * ax + sc.cos * ay;
}
/* A segment a -> b (prop frame, z above the prop's floor) against the octagon e grown by r, from far below the floor up to top: like ff_box_sweep (a body touching a face and moving into it is
 * stopped at once, a body already inside is left to the caller), over 5 slabs. */
static inline int ff_oct_sweep(const float la[3], const float lb[3], const float e[8], float r, float top, ff_hit_t *hit) {
    const float eps = 1e-4f;
    float t0 = -1e9f, t1 = 1.0f, nrm[3] = { 0, 0, 0 };
    for (int i = 0; i < 5; i++) {
        const float n0 = i < 4 ? ff_oct_dir[i][0] : 0.0f, n1 = i < 4 ? ff_oct_dir[i][1] : 0.0f, n2 = i < 4 ? 0.0f : 1.0f;
        const float lo = i < 4 ? -(e[i + 4] + r) : -1e3f, hi = i < 4 ? e[i] + r : top;
        const float sa = shz_dot6f(la[0], la[1], la[2], n0, n1, n2), d = (lb[0] - la[0]) * n0 + (lb[1] - la[1]) * n1 + (lb[2] - la[2]) * n2;
        if (shz_fabsf(d) < 1e-9f) {
            if (sa <= lo + eps || sa >= hi - eps) return 0;   /* beside the shape and not moving across it */
            continue;
        }
        float ta = (lo - sa) / d, tb = (hi - sa) / d, sign = -1.0f;
        if (ta > tb) { const float s = ta; ta = tb; tb = s; sign = 1.0f; }
        if (ta > t0) { t0 = ta; nrm[0] = n0 * sign; nrm[1] = n1 * sign; nrm[2] = n2 * sign; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    if (t1 <= 0.0f || t0 >= 1.0f) return 0;   /* behind it, or short of it */
    if (t0 > 0.0f) {
        hit->fraction = t0;
        hit->normal[0] = nrm[0]; hit->normal[1] = nrm[1]; hit->normal[2] = nrm[2];
        return 1;
    }
    /* t0 <= 0: the start is ON the grown shape (the slide left it exactly at the contact, so float noise puts it a hair inside). The slab method's largest entry is then any slab
     * behind the body, not the face it touches: the slide clipped the move against that wrong normal, then the next, and every bump ended at fraction 0 with the move used up
     * (her report 2026-10-27: stuck on props in OUTPOST / FIREFIGHT, tests/firefight_props_slide_test.c). OpenCE's features block only a move that goes INTO the face the point lies on
     * (physics/collisions.c collision_move_point :1273 via collision_features_test_vector; src/bipmove.c prism_test_vector) and the rest of the move is clipped to that plane
     * (clip_velocity_to_plane :1227) and goes on: so here a start on the surface is a contact only with a face it touches and moves into, the one it moves into fastest. */
    {
        const float touch = 2e-3f;   /* > the caller's 1e-4 inside band and the clip's 0.001 push-off */
        const float mx = lb[0] - la[0], my = lb[1] - la[1], mz = lb[2] - la[2];
        float best = 1e-6f + 2e-3f * shz_sqrtf(shz_mag_sqr3f(mx, my, mz));   /* the inside branch's float noise of a clipped move (ff_prop_trace) */
        int found = 0;
        for (int i = 0; i < 5; i++) {
            const float n0 = i < 4 ? ff_oct_dir[i][0] : 0.0f, n1 = i < 4 ? ff_oct_dir[i][1] : 0.0f, n2 = i < 4 ? 0.0f : 1.0f;
            const float lo = i < 4 ? -(e[i + 4] + r) : -1e3f, hi = i < 4 ? e[i] + r : top;
            const float sa = shz_dot6f(la[0], la[1], la[2], n0, n1, n2), d = (lb[0] - la[0]) * n0 + (lb[1] - la[1]) * n1 + (lb[2] - la[2]) * n2;
            if (sa >= hi - touch && -d > best) { best = -d; found = 1; hit->normal[0] = n0; hit->normal[1] = n1; hit->normal[2] = n2; }
            if (sa <= lo + touch && d > best) { best = d; found = 1; hit->normal[0] = -n0; hit->normal[1] = -n1; hit->normal[2] = -n2; }
        }
        if (!found) return 0;   /* on the surface and leaving it, or sliding along it: free */
        hit->fraction = 0.0f;
        return 1;
    }
}

/* A body's sweep against one live prop: its octagon (ff_kind_shape) turned by the yaw, centred on the prop's spot, from its floor (p->fz) up to its top, grown by the radius. Returns 1 and fills
 * hit (world normal). */
static inline int ff_prop_trace(const ff_prop_t *p, const ff_kind_t *kd, const float a[3], const float b[3], float radius, ff_hit_t *hit) {
    const shz_sincos_t sc = shz_sincosf(p->yaw);
    float la[3], lb[3], e[8];
    ff_prop_local(p, sc, a[0], a[1], la); ff_prop_local(p, sc, b[0], b[1], lb);
    la[2] = a[2] - p->fz; lb[2] = b[2] - p->fz;   /* heights above the prop's own floor (b2: a BSP arena's floor is not z 0) */
    ff_kind_shape(kd, e);
    ff_hit_t h;
    int inside = la[2] < kd->h + radius - 1e-4f;
    float best = 1e30f, n[3] = { 0, 0, 0 };
    for (int k = 0; k < 4 && inside; k++) {
        const float s = shz_vec2_dot(shz_vec2_init(la[0], la[1]), shz_vec2_init(ff_oct_dir[k][0], ff_oct_dir[k][1])), dh = e[k] + radius - s, dl = e[k + 4] + radius + s;
        if (dh <= 1e-4f || dl <= 1e-4f) inside = 0;
        if (dh < best) { best = dh; n[0] = ff_oct_dir[k][0]; n[1] = ff_oct_dir[k][1]; }
        if (dl < best) { best = dl; n[0] = -ff_oct_dir[k][0]; n[1] = -ff_oct_dir[k][1]; }
    }
    if (inside) {
        /* A body already inside the grown shape (a spawn on a prop, an unstick that could not finish). Its two spheres (feet, head) must agree on the way out, or each blocks the other and the
         * body is trapped: the way out is the nearest side face for any height up to the prop's top (the centre above the top leaves over it), never a mix. Moving out is free, deeper is stopped. */
        if (la[2] >= kd->h) { n[0] = n[1] = 0.0f; n[2] = 1.0f; }
        const float mx = lb[0] - la[0], my = lb[1] - la[1], mz = lb[2] - la[2];
        if (shz_dot6f(mx, my, mz, n[0], n[1], n[2]) >= -(1e-6f + 2e-3f * shz_sqrtf(shz_mag_sqr3f(mx, my, mz)))) return 0;   /* leaving, or sliding along the face (the tolerance is the float noise of a clipped move) */
        h.fraction = 0.0f; h.normal[0] = n[0]; h.normal[1] = n[1]; h.normal[2] = n[2];
    } else if (!ff_oct_sweep(la, lb, e, radius, kd->h + radius, &h)) return 0;
    hit->fraction = h.fraction;
    hit->normal[0] = sc.cos * h.normal[0] - sc.sin * h.normal[1];
    hit->normal[1] = shz_vec2_dot(shz_vec2_init(sc.sin, sc.cos), shz_vec2_init(h.normal[0], h.normal[1]));
    hit->normal[2] = h.normal[2];
    return 1;
}

static inline float ff_barrier_trace(const ff_world_t *w, const float a[3], const float b[3], float radius, float normal[3]);

/* 1 when c (a body's lowest sphere centre) lies inside prop p's grown octagon below the prop's top (heights from the prop's floor, p->fz): what ff_unstick walks a body out of. */
static inline int ff_prop_holds(const ff_world_t *w, const ff_prop_t *p, const float c[3], float radius) {
    const ff_kind_t *kd = &w->kind[p->kind];
    const float bound = (kd->hx > kd->hy ? kd->hx : kd->hy) * 1.4143f + radius, ax = c[0] - p->x, ay = c[1] - p->y;   /* holds the octagon at any yaw */
    if (shz_vec2_magnitude_sqr(shz_vec2_init(ax, ay)) >= bound * bound || c[2] - p->fz >= kd->h) return 0;
    const shz_sincos_t sc = shz_sincosf(p->yaw);
    float l[2], e[8];
    ff_prop_local(p, sc, c[0], c[1], l);
    ff_kind_shape(kd, e);
    for (int k = 0; k < 4; k++) {
        const float s = shz_vec2_dot(shz_vec2_init(l[0], l[1]), shz_vec2_init(ff_oct_dir[k][0], ff_oct_dir[k][1]));
        if (s >= e[k] + radius - 1e-4f || s <= -(e[k + 4] + radius) + 1e-4f) return 0;
    }
    return 1;
}
/* From c inside p's grown octagon: how far along the world direction (dx, dy) its edge is. */
static inline float ff_prop_exit(const ff_world_t *w, const ff_prop_t *p, const float c[3], float dx, float dy, float radius) {
    const shz_sincos_t sc = shz_sincosf(p->yaw);
    float l[2], e[8], t = 1e30f;
    ff_prop_local(p, sc, c[0], c[1], l);
    ff_kind_shape(&w->kind[p->kind], e);
    const float ldx = shz_vec2_dot(shz_vec2_init(sc.cos, sc.sin), shz_vec2_init(dx, dy)), ldy = -sc.sin * dx + sc.cos * dy;
    for (int k = 0; k < 4; k++) {
        const float s = shz_vec2_dot(shz_vec2_init(l[0], l[1]), shz_vec2_init(ff_oct_dir[k][0], ff_oct_dir[k][1])), v = shz_vec2_dot(shz_vec2_init(ldx, ldy), shz_vec2_init(ff_oct_dir[k][0], ff_oct_dir[k][1]));
        float tk = 1e30f;
        if (v > 1e-6f) tk = (e[k] + radius - s) / v;
        else if (v < -1e-6f) tk = (-(e[k + 4] + radius) - s) / v;
        if (tk < t) t = tk;
    }
    return t > 0.0f ? t : 0.0f;
}
#define FF_UNSTICK_REACH 4.0f   /* wu: a way out longer than this is no way out */
#define FF_UNSTICK_WAYS 40
/* Along the world direction (dx, dy) from c: the distance to the first point no live prop holds (two or more props in a row are passed through), 1e30 past FF_UNSTICK_REACH. */
static inline float ff_free_along(const ff_world_t *w, const float c[3], float dx, float dy, float radius) {
    float t = 0.0f;
    for (int hop = 0; hop < 8; hop++) {
        const float q[3] = { c[0] + dx * t, c[1] + dy * t, c[2] };
        int held = -1;
        for (unsigned i = 0; i < w->count && held < 0; i++) if (w->prop[i].live && ff_prop_holds(w, &w->prop[i], q, radius)) held = (int)i;
        if (held < 0) return t;
        t += ff_prop_exit(w, &w->prop[held], q, dx, dy, radius) + 0.003f;
        if (t > FF_UNSTICK_REACH) return 1e30f;
    }
    return 1e30f;
}

/* Walks a body out of the props (P70 unstick, her 2nd playtest; b2 rewrite: she was stuck between two props, A pushed her into B and B back into A). c: the body's lowest sphere centre,
 * radius its radius. When c is inside the grown shape of ANY live prop below its top, out[] gets this tick's horizontal move (at most max_step) and the function returns 1; else 0.
 * The way out is the SHORTEST of a fixed set of directions (every face normal of every prop holding the body, both ways, and 16 compass directions) to a point that NO live prop holds,
 * inside the barrier. OpenCE's put-out, units/bipeds.c biped_fix_position (players.c 2074-2124 places a player with it), tries a fixed table of offsets and takes the first that is
 * free of every collision; this takes the nearest free one so the walk is short. The chosen way's length drops by the step every tick, so a body never turns back (no A -> B -> A). The
 * caller sweeps the move against the level and the barrier (level.c firefight_unstick, skip_props) and adds it once a tick. */
static inline int ff_unstick(const ff_world_t *w, const float c[3], float radius, float max_step, float out[2]) {
    float way[FF_UNSTICK_WAYS][2];
    unsigned n = 0;
    for (unsigned i = 0; i < w->count; i++) {
        const ff_prop_t *p = &w->prop[i];
        if (!p->live || !ff_prop_holds(w, p, c, radius)) continue;
        const shz_sincos_t sc = shz_sincosf(p->yaw);
        for (int k = 0; k < 4 && n + 2u <= FF_UNSTICK_WAYS - 16u; k++) {
            const float wx = sc.cos * ff_oct_dir[k][0] - sc.sin * ff_oct_dir[k][1], wy = shz_vec2_dot(shz_vec2_init(sc.sin, sc.cos), shz_vec2_init(ff_oct_dir[k][0], ff_oct_dir[k][1]));
            way[n][0] = wx; way[n][1] = wy; n++;
            way[n][0] = -wx; way[n][1] = -wy; n++;
        }
    }
    if (!n) return 0;
    for (int j = 0; j < 16; j++) { const shz_sincos_t s = shz_sincosf((float)j * 0.39269908f); way[n][0] = s.cos; way[n][1] = s.sin; n++; }
    float best = 1e30f, bx = 0.0f, by = 0.0f;
    const float lim = ff_radius(w) - radius - 0.01f, ox = ff_origin_x(w), oy = ff_origin_y(w);
    for (unsigned k = 0; k < n; k++) {
        const float t = ff_free_along(w, c, way[k][0], way[k][1], radius);
        if (!(t < best - 1e-5f)) continue;   /* the first of equals wins: deterministic */
        if (ff_barrier_on(w)) {
            const float ex = c[0] + way[k][0] * t - ox, ey = c[1] + way[k][1] * t - oy;
            if (shz_vec2_magnitude_sqr(shz_vec2_init(ex, ey)) > lim * lim) continue;   /* the way out may not end past the barrier */
        }
        best = t; bx = way[k][0]; by = way[k][1];
    }
    if (best >= 1e30f) return 0;   /* nowhere free within reach: the body keeps its own walk out (ff_prop_trace lets it leave) */
    const float step = best < max_step ? best : max_step;
    out[0] = bx * step; out[1] = by * step;
    return 1;
}

/* The nearest hit of a sphere of `radius` swept a -> b against the arena's own shapes: the floor, the barrier from inside and, for a body (radius FF_PROP_RAY_R or more), the live props' boxes.
 * Returns 1 and fills hit. A ray (a bullet) meets the props' CE collision tags instead: level.c firefight_extra_trace asks objcoll_trace for it. */
static inline int ff_trace(const ff_world_t *w, const float a[3], const float b[3], float radius, ff_hit_t *hit) {
    hit->fraction = 1.0f; hit->normal[0] = hit->normal[1] = 0.0f; hit->normal[2] = 1.0f;
    int found = 0;
    /* the floor: the sphere centre may not go below `radius`. A body already at or under it that moves down stops there at once (it cannot fall through). A BSP arena's floor is the level's. */
    if (!w->bsp && b[2] < a[2] && b[2] < radius) {
        float f = a[2] <= radius + 1e-5f ? 0.0f : (a[2] - radius) / (a[2] - b[2]);
        if (f < 1.0f) { hit->fraction = f; hit->normal[0] = hit->normal[1] = 0.0f; hit->normal[2] = 1.0f; found = 1; }
    }
    /* the barrier: the centre stays within the radius - radius of the axis (a BSP arena's centre, else the origin); the normal faces the arena. */
    {
        float n[3] = { 0.0f, 0.0f, 0.0f };   /* (set by a hit only) */
        const float t = ff_barrier_trace(w, a, b, radius, n);
        if (t < hit->fraction) { hit->fraction = t; hit->normal[0] = n[0]; hit->normal[1] = n[1]; hit->normal[2] = n[2]; found = 1; }
    }
    if (w->skip_props) return found;   /* level.c's unstick sweep: the way out of the props is already chosen (ff_unstick) */
    const float sx0 = (a[0] < b[0] ? a[0] : b[0]) - radius, sx1 = (a[0] > b[0] ? a[0] : b[0]) + radius;   /* the sweep's bound, for a cheap reject: every prop is live now (up to FF_PROPS_ALL) */
    const float sy0 = (a[1] < b[1] ? a[1] : b[1]) - radius, sy1 = (a[1] > b[1] ? a[1] : b[1]) + radius, sz0 = (a[2] < b[2] ? a[2] : b[2]) - radius;
    for (unsigned i = 0; i < w->count; i++) {
            const ff_prop_t *p = &w->prop[i];
            ff_hit_t h;
            if (radius < FF_PROP_RAY_R && !w->kind[p->kind].box_only) continue;   /* a ray meets a tagged prop's CE collision tag instead */
            const ff_kind_t *kd = &w->kind[p->kind];
            const float br = (kd->hx > kd->hy ? kd->hx : kd->hy) * 1.4143f;   /* a circle round the bind box centre that holds the octagon at any yaw */
            if (p->x + br < sx0 || p->x - br > sx1 || p->y + br < sy0 || p->y - br > sy1 || sz0 >= p->fz + kd->h) continue;
            if (p->live && ff_prop_trace(p, kd, a, b, radius, &h) && h.fraction < hit->fraction) { *hit = h; found = 1; }
        }
    return found;
}

/* The barrier alone: the fraction (1 = none) of a sphere of `radius` swept a -> b before its centre leaves the circle of radius - radius round the axis, and the wall's normal (facing the
 * arena, level). A body already outside stops at once (fraction 0) when it moves further out; moving back in is free. ff_trace uses it, and so does level.c for the OpenCE mover's walk
 * (player_clip / bip_world_clip), which does not go through coll_trace (her second playtest, addendum 3 G: "she can walk through the barrier" on a BSP arena). */
/* SEALS: the fraction (1 = none) of a sphere of `radius` swept a -> b before it meets one of the arena's sealers (ff_seal_t), and that wall's normal (facing the side a is on). Each is two
 * sided: a sweep that starts within `radius` of the wall stops at once when it goes deeper and is free to back off, as the barrier treats a body on its line. */
static inline float ff_seal_trace(const ff_bsp_arena_t *ar, const float a[3], const float b[3], float radius, float normal[3]) {
    float best = 1.0f;
    const shz_vec2_t pa = shz_vec2_init(a[0], a[1]), pb = shz_vec2_init(b[0], b[1]);
    for (unsigned i = 0; i < ar->seal_count; i++) {
        const ff_seal_t *s = &ar->seal[i];
        const shz_vec2_t c = shz_vec2_init(s->c[0], s->c[1]), n = shz_vec2_init(s->n[0], s->n[1]);
        const float sa = shz_vec2_dot(shz_vec2_sub(pa, c), n), sb = shz_vec2_dot(shz_vec2_sub(pb, c), n);
        if ((sa > radius && sb > radius) || (sa < -radius && sb < -radius)) continue;   /* the whole sweep on one side, clear of it */
        const float side = sa >= 0.0f ? 1.0f : -1.0f;
        float t;
        if (sa * side <= radius) {   /* starts on the wall: stop when going deeper, backing off is free */
            if ((sb - sa) * side >= 0.0f) continue;
            t = 0.0f;
        } else t = (sa - side * radius) / (sa - sb);   /* sa and sb differ: b is within radius of the wall or past it */
        if (t >= best) continue;
        const float pz = shz_lerpf(a[2], b[2], t);
        const float along = shz_vec2_dot(shz_vec2_sub(shz_vec2_lerp(pa, pb, t), c), shz_vec2_init(-s->n[1], s->n[0]));
        if (along > s->half + radius || along < -s->half - radius || pz < s->z0 - radius || pz > s->z1 + radius) continue;   /* past its edges: the doorway's frame is the level's */
        best = t;
        normal[0] = side * s->n[0]; normal[1] = side * s->n[1]; normal[2] = 0.0f;
    }
    return best;
}

static inline float ff_barrier_trace(const ff_world_t *w, const float a[3], const float b[3], float radius, float normal[3]) {
    float fraction = w->bsp && w->bsp->seal_count ? ff_seal_trace(w->bsp, a, b, radius, normal) : 1.0f;   /* SEALS: the doorways out of the play area, barrier or not */
    if (!ff_barrier_on(w)) return fraction;   /* OUTPOST M2: a room's walls contain the fight, no barrier */
    {
        const float lim = ff_radius(w) - radius, lim2 = lim * lim, ox = ff_origin_x(w), oy = ff_origin_y(w);
        const float dx = b[0] - a[0], dy = b[1] - a[1];
        const shz_vec2_t va = shz_vec2_init(a[0] - ox, a[1] - oy), vd = shz_vec2_init(dx, dy);
        const float qa = shz_vec2_magnitude_sqr(vd), c = shz_vec2_magnitude_sqr(va) - lim2;
        if (qa > 1e-12f && shz_vec2_magnitude_sqr(shz_vec2_init(b[0] - ox, b[1] - oy)) > lim2) {
            const float qb = 2.0f * shz_vec2_dot(va, vd), disc = qb * qb - 4.0f * qa * c;
            float t = 0.0f;
            if (c >= 0.0f) {                                /* already outside: stop when going further out (the slide pushes along the wall); coming back in is free */
                if (qb <= 0.0f) return fraction;   /* (SEALS: a sealer met on the way still counts) */
                t = 0.0f;
            } else if (disc > 0.0f) {
                t = (-qb + shz_sqrtf(disc)) / (2.0f * qa);
                /* inside now (c < 0), past the wall at b: the root lies in [0, 1]. A body on the wall (c a few 1e-5 under 0) can round it just under 0 (OUTPOST M2's walk test at
                 * CRASH SITE, (24, -58.3): t -1.6e-5, a 0.12 wu step through). A contract piece stops such a step at the wall (t 0). The free-play rows keep today's arithmetic
                 * byte for byte (the M2 rule; the same fix for them is the lead's call). */
                if (t < 0.0f && w->bsp && w->bsp->pick == FF_PICK_CONTRACT) t = 0.0f;
            }
            if (t < fraction && t >= 0.0f && t < 1.0f) {
                const float px = a[0] - ox + dx * t, py = a[1] - oy + dy * t, len = shz_vec2_magnitude(shz_vec2_init(px, py));   /* shz_sqrtf: 0 stays 0 */
                fraction = t;
                normal[0] = len > 1e-6f ? -px / len : 0.0f; normal[1] = len > 1e-6f ? -py / len : 0.0f; normal[2] = 0.0f;
            }
        }
    }
    return fraction;
}

/* The floor height under (x, y): 0 on the plane (z = 0); a BSP arena's level floor (w->ground), the centre's height where it has none. The props are not stood on here any more: their
 * collision is the CE tag (objcoll), whose top the mover walks on. The draw and the pickups' resting height read it. */
static inline float ff_floor_at(const ff_world_t *w, float x, float y) {
    if (!w->bsp || !w->ground) return 0.0f;
    float nz;
    const float z = w->ground(x, y, &nz);
    return z == FF_NO_GROUND ? w->bsp->centre[2] : z;
}

/* Horizontal distance from the point (px, py) to the wall segment a -> b (their x, y). */
static inline float ff_segment_distance(float px, float py, const float a[3], const float b[3]) {
    const shz_vec2_t ab = shz_vec2_init(b[0] - a[0], b[1] - a[1]), ap = shz_vec2_init(px - a[0], py - a[1]);
    const float l2 = shz_vec2_magnitude_sqr(ab);
    float t = l2 > 1.0e-9f ? shz_vec2_dot(ap, ab) / l2 : 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return shz_vec2_magnitude(shz_vec2_init(ap.x - ab.x * t, ap.y - ab.y * t));
}
/* The barrier wall's opacity 0..1 for a stretch of wall at horizontal distance d from the camera: nothing from FF_BARRIER_FADE out, smoothly in to FF_BARRIER_FULL, then brighter again
 * towards the touch (0.55 at FF_BARRIER_FULL, 1 at the wall); level.c draws each segment with its own d and skips the ones beyond FF_BARRIER_FADE. */
static inline float ff_barrier_alpha_d(float d) {
    if (d >= FF_BARRIER_FADE) return 0.0f;
    if (d < 0.0f) d = 0.0f;
    const float span = FF_BARRIER_FADE - FF_BARRIER_FULL;
    float k = (FF_BARRIER_FADE - d) * (1.0f / span);
    if (k > 1.0f) k = 1.0f;
    const float smooth = shz_smoothstepf(k, 0.0f, 1.0f);
    const float touch = d >= FF_BARRIER_FULL ? 0.0f : 1.0f - d * (1.0f / FF_BARRIER_FULL);
    return smooth * (0.55f + 0.45f * touch);
}
/* The same for a point at radius r from the axis: its distance to the edge is the distance to the wall (the edge test and the old callers). */
static inline float ff_barrier_alpha(const ff_arena_t *arena, float r) { return ff_barrier_alpha_d(arena->radius - r); }

#endif

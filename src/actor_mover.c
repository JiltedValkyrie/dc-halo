/* The gameplay actors on OpenCE's biped mover. See actor_mover.h for the map of OpenCE functions.
 *
 * Math: SH4ZAM (shz_sincosf for the facing, shz_vec2_dot2 for the step in the facing frame, shz_vec2_dot / shz_vec2_magnitude_sqr / shz_vec3_magnitude_sqr for the dots and squared lengths, shz_vec2_magnitude for the root (zero-safe, tests/test_zero_vector.py),
 * shz_divf); the only scalar arithmetic left is single products and sums of floats that have no SH4ZAM function (the slope scale blends, the velocity scalings). Everything physical is src/bipmove.c.
 *
 * Dreamcast adaptations (everything else is OpenCE's):
 *   - The animation does not drive the AI: movement_desired is the port's per tick step (kind speed, gameplay.c move_actor), not the clip's frame_info
 *     (bipeds.c:3653-3702 reads dx, dy of the clip). The mover aligns it with the ground plane and presses it into the floor exactly as OpenCE does for the
 *     clip's motion (bipeds.c:2468-2561).
 *   - A body is stepped only on the ticks it walks (and, while airborne, by the settle pass): OpenCE runs biped_update_physics for every biped every tick,
 *     which on the ground with no motion changes nothing but the ground plane. An idle actor therefore costs no mover time (CPU).
 *   - Other bipeds, machines (door panels) and vehicles are not features of the move (bipmove.h "Objects"): level.c clips the result with the door panels as before
 *     (devices_trace post clip). Placed scenery IS: its coll tag parts are features of the same collision_move_pill pass (src/objcoll.c objcoll_gather -> bipmove.c append_part).
 *   - A fall is only half of OpenCE's: gravity and the landing are the mover's, and a body that passes the tag's maximum falling velocity is reported (amove_fell, level.c
 *     kills it like biped_falling_damage's maximum_distance_damage branch, bipeds.c:838-851). NOT done: the harmful fall damage (collision_velocity against the
 *     minimum / maximum damage velocities, :820-835) and the hard landing freeze (biped_start_landing :893, movement penalty): they need the falling damage tag's damage
 *     effects and the landing state of the actor's animation graph, neither of which is wired. A scope choice, not a Dreamcast limit.
 *   - A body that appears with its sphere centre inside solid (the structure or a prop's hull; 28 compiled spawn rows: feet 0.15-0.3 wu under the floor, chest in the floor) is moved
 *     to the nearest free spot by OpenCE's own collision_fix_pill (bipmove_fix_pill, the repair bipeds.c:1256 uses for a placement), else raised up to 1 wu (my adaptation: the fix needs a free
 *     offset within two radii and a floor can be thicker), before its first step. Without it gravity never ends. The player's placement repair is biped_fix_position's whole fudge vector
 *     loop (pill_repair, K2-C4).
 *   - The stateless probe (steering) stops at an airborne step that does not land within AMOVE_PROBE_DROP and is bounded to AMOVE_PROBE_MAX_STEPS steps (CPU).
 *   - The PLAYER (amove_player_step, K2): since 2026-10-30 level.c feeds the mover OpenCE's velocity model from the tags (src/player_motion.h: bipeds.c:3765-3854 speeds, acceleration, the sneak
 *     blend, the jump velocity, the landing freeze). One mover call per rendered frame of `dt` seconds (the displacement is velocity * dt and the gravity g * dt^2: the per-call gravity of
 *     bipmove.c is corrected by pre-adding the difference). Not modelled: the stun penalty (body_stun), movement_penalty. Everything physical is OpenCE's:
 *     the pill (:664), collision_move_pill (:2633), the support rule (:2842), the uphill / downhill speed scales. docs/PERF_NOTES.md "K2" lists every remaining difference.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#if defined(__SH4__) || defined(_arch_dreamcast)
#include <malloc.h>
#define AM_ALLOC32(n) memalign(32, (n))
#else
#define AM_ALLOC32(n) malloc(n)
#endif
#include <sh4zam/shz_sh4zam.h>
#include "actor_mover.h"
#include "bipmove.h"
#include "collision.h"
#include "finite_f32.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static float fall_limit = AMOVE_MAX_FALL_VELOCITY;   /* #530: amove_set_fall_limit */
#define AMOVE_FALL_LIMIT fall_limit
#else
#define AMOVE_FALL_LIMIT AMOVE_MAX_FALL_VELOCITY
#endif
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define MAX_KINDS 40            /* the .dcm holds 8-19 bipd rows per map */
#define MAX_VARIANTS 64         /* 14-36 actv -> bipd pairs per map */
#define PHYS_HEAD 16            /* biped_count, row_size, player_unit_tag, variant_count (tools/assets/collision_features.py PHYS_HEAD) */
#define PHYS_PLAYER_BYTES 72    /* 17 player information floats + global_gravity */

typedef struct {
    bipmove_actor_t st;
    float last[3];              /* where the mover left the body */
    uint32_t id, variant, stamp;
    uint8_t valid, kind_gp;
    uint8_t fell;               /* passed the maximum falling velocity since amove_fell was last read */
    uint8_t flying;             /* the row is a flying biped (always airborne): the settle pass leaves it alone */
    float air_low;              /* the player: the lowest origin height of this airborne stretch (the wall redo of amove_player_step_aim allows AMOVE_WALL_BUDGET above it) */
} body_t;

static struct {
    int enabled;                /* the runtime switch */
    int on;                     /* this BSP: the mover is loaded */
    bipmove_bsp_t *bsp;
    void *blob;
    size_t dcm_size;
    int kind_count, variant_count;
    bipmove_kind_t kinds[MAX_KINDS];
    uint32_t variant_tag[MAX_VARIANTS], variant_unit[MAX_VARIANTS];
    bipmove_kind_t fallback;    /* a plain 0.2 wu sphere: no row at all */
    bipmove_kind_t player;      /* the matg player unit's row (the cyborg): the pill of amove_player_step */
    int ready;
} M = { .enabled = AMOVE_DEFAULT_ON };

#define BIPED_IMMUNE_TO_FALLING_DAMAGE (1u << 7)   /* units/biped_definitions.h flag bit order */
#define REAL_EPSILON 1.0e-4f

static size_t (*heap_probe)(void);
static body_t bodies[AMOVE_SLOTS];   /* the actor slots, the corpse slots, the player */
#if DCE_MULTIPLAYER
/* Reuse an actor slot for a remote human. Its existing kind byte marks ownership;
 * amove_reset releases it before AI/corpse reuse. No additional body pool. */
#define AMOVE_HUMAN_KIND GP_KINDS
static body_t *human_body(unsigned body, uint32_t id) {
    if (body >= GP_MAX_ACTORS || id == GP_INVALID_ID) return NULL;
    body_t *b = &bodies[body];
    return b->valid && b->kind_gp == AMOVE_HUMAN_KIND && b->id == id ? b : NULL;
}
#endif
static amove_frame_t frame;
uint32_t amove_total_moves, amove_total_resets, amove_total_repair_failed;

/* F-AI-HENS-EYES: AI-only hens-eyes look-ahead (1 ray ahead + 2 feelers) + 2D clearance grid + forward corridor cache.
 * Default OFF (0). Campaign + Firefight AI ONLY (2026-11-27; player and all MP never touch this path).
 * RAM: hens_grid[512] (4,096 B) + hens_bodies[52] (2,080 B) = 6,176 B bss. */
#define HENS_GRID_N       512u
#define HENS_GRID_MASK    (HENS_GRID_N - 1u)
#define HENS_CELL_CLEAR   1u
#define HENS_CELL_BLOCKED 2u
#define HENS_LOOK_LEN     2.40f
#define HENS_MAX_SAFE     2.10f
#define HENS_MAX_TICKS    28u
#define HENS_FAIL_COOLDOWN 3u
typedef struct {
    uint32_t key;
    int16_t z_q;
    uint8_t flags;
    uint8_t gen;
} hens_cell_t;
typedef struct {
    float origin[3];
    float dir[2];
    float plane_n[3];
    float dist_left;
    uint8_t valid;
    uint8_t ticks_left;
    uint8_t cooldown;
    uint8_t pad;
} hens_body_t;
static int hens_ai_on;
static uint8_t hens_gen = 1u;
static hens_cell_t hens_grid[HENS_GRID_N];
static hens_body_t hens_bodies[AMOVE_BODIES];
static amove_hens_stats_t hens_stat;
void amove_set_hens_ai(int on) { hens_ai_on = on != 0; }
int amove_hens_ai(void) { return hens_ai_on; }
void amove_hens_stats(amove_hens_stats_t *out) { if (out) *out = hens_stat; }

static inline uint32_t hens_cell_key(const float p[3], uint32_t *out_idx) {
    int32_t cx = (int32_t)shz_floorf(p[0] * 2.0f);
    int32_t cy = (int32_t)shz_floorf(p[1] * 2.0f);
    int32_t cz = (int32_t)shz_floorf(p[2]);
    uint32_t ux = (uint32_t)(cx + 32768) & 0xFFFFu;
    uint32_t uy = (uint32_t)(cy + 32768) & 0xFFFFu;
    uint32_t uz = (uint32_t)(cz + 128) & 0xFFu;
    uint32_t h = (ux * 73856093u) ^ (uy * 19349663u) ^ (uz * 83492791u);
    *out_idx = h & HENS_GRID_MASK;
    return (uz << 24) ^ (uy << 12) ^ ux ^ 0x80000000u;
}

static inline int hens_grid_get(const float p[3], float *out_z) {
    uint32_t idx;
    uint32_t key = hens_cell_key(p, &idx);
    const hens_cell_t *c = &hens_grid[idx];
    if (c->gen != hens_gen || c->key != key) return 0;
    if (out_z) *out_z = (float)c->z_q * (1.0f / 256.0f);
    return (int)c->flags;
}

static inline void hens_grid_stamp(const float p[3], uint8_t flag) {
    uint32_t idx;
    uint32_t key = hens_cell_key(p, &idx);
    hens_cell_t *c = &hens_grid[idx];
    if (c->gen == hens_gen && c->key == key && c->flags == HENS_CELL_BLOCKED) return;   /* never overwrite a known obstacle */
    c->key = key;
    c->gen = hens_gen;
    c->flags = flag;
    float zc = p[2] * 256.0f;
    if (zc > 32760.0f) zc = 32760.0f;
    else if (zc < -32760.0f) zc = -32760.0f;
    c->z_q = (int16_t)zc;
}

static void hens_reset_all(void) {
    dce_memset(hens_bodies, 0, sizeof hens_bodies);
    hens_gen++;
    if (hens_gen == 0u) { dce_memset(hens_grid, 0, sizeof hens_grid); hens_gen = 1u; }
}

void amove_set_enabled(int on) { M.enabled = on != 0; }
void amove_set_heap_probe(size_t (*free_bytes)(void)) { heap_probe = free_bytes; }
int amove_enabled(void) { return M.enabled; }
int amove_on(void) { return M.on; }
const char *amove_mode(void) { return M.on ? "bip" : "old"; }
void amove_add_us(uint32_t us) { frame.us += us; }
void amove_frame_read_reset(amove_frame_t *out) { if (out) *out = frame; dce_memset(&frame, 0, sizeof frame); }

static amove_sweep_probe_fn sweep_probe;     /* I2: junior's sweep (NULL: none) */
static int probe_mode = AMOVE_PROBE_OLD;
static amove_probe_report_t probe_total;     /* COMPARE totals since the last amove_load */
static int fast_ai_on;                       /* F-AI-FAST-COLL: default 0 (exact); campaign + Firefight AI only, player and MP never set it */
static bipmove_entry_t ai_entry[AMOVE_BODIES]; /* 52 x 24 B = 1,248 B bss (AI/corpse slots only, never player) */
static const amove_body_t *g_sweep_who;
void amove_set_sweep_probe(amove_sweep_probe_fn fn) { sweep_probe = fn; }
void amove_set_probe_mode(int mode) { probe_mode = mode == AMOVE_PROBE_SWEEP || mode == AMOVE_PROBE_COMPARE ? mode : AMOVE_PROBE_OLD; }
int amove_probe_mode(void) { return sweep_probe ? probe_mode : AMOVE_PROBE_OLD; }
void amove_probe_report(amove_probe_report_t *out) { if (out) *out = probe_total; }
void amove_set_fast_ai(int on) {
    int v = on != 0;
    if (v != fast_ai_on) {
        fast_ai_on = v;
        for (unsigned i = 0; i < AMOVE_BODIES; i++) ai_entry[i].valid = 0;
        printf("AI FAST COLL %s\n", v ? "ON" : "OFF");   /* on a change only (a load or the DEBUG row), every serial tier */
    }
}
int amove_fast_ai(void) { return fast_ai_on; }

size_t amove_memory(void) {
    /* the .dcm, the BSP struct, its decode cache, and the shared scratch of bipmove.c when the mover is its only holder (with the scenery parts of objcoll.c loaded the scratch is theirs
     * too and is not counted twice) */
    return M.on ? bipmove_memory(M.bsp) + (bipmove_scratch_users() <= 1 ? bipmove_scratch_bytes() : 0) : 0;
}

void amove_reset(unsigned body) {
    if (body < AMOVE_SLOTS) bodies[body].valid = 0;
    if (body < AMOVE_BODIES) { ai_entry[body].valid = 0; hens_bodies[body].valid = 0; }
}
void amove_reset_all(void) {
    for (unsigned i = 0; i < AMOVE_SLOTS; i++) bodies[i].valid = 0;
    for (unsigned i = 0; i < AMOVE_BODIES; i++) ai_entry[i].valid = 0;
    hens_reset_all();
}
int amove_airborne(unsigned body) { return body < AMOVE_BODIES && bodies[body].valid && bodies[body].st.airborne; }
#if DCE_MULTIPLAYER
static body_t *ai_body(unsigned body) { return body < AMOVE_BODIES && bodies[body].valid && bodies[body].kind_gp != AMOVE_HUMAN_KIND ? &bodies[body] : NULL; }
int amove_velocity(unsigned body, float out[3]) {
    const body_t *b = ai_body(body);
    if (!b) return 0;
    for (int k = 0; k < 3; k++) out[k] = b->st.velocity[k] * 30.0f;   /* wu a tick -> wu/s */
    return 1;
}
void amove_push(unsigned body, const float dv[3]) {   /* #77 a gravity lift: the push lifts the body off the floor (bipmove_actor_step flies an airborne body on its velocity) */
    body_t *b = ai_body(body);
    if (!b) return;
    for (int k = 0; k < 3; k++) b->st.velocity[k] = shz_fmaf(dv[k], 1.0f / 30.0f, b->st.velocity[k]);
    if (b->st.velocity[2] > 0.0f) b->st.airborne = 1;
}
#endif
/* A flying biped is always airborne (bipeds.c:889 biped_flying_through_air excludes it unless dead): only a walker that left the ground is falling. */
int amove_falling(unsigned body) { return amove_airborne(body) && !bodies[body].flying; }

static uint32_t rd32(const uint8_t *p) { uint32_t v; dce_memcpy(&v, p, 4); return v; }

static void probe_jobs_clear(void);
void amove_unload(void) {
    if (M.bsp) bipmove_free(M.bsp);
    free(M.bsp);
    free(M.blob);
    M.bsp = NULL; M.blob = NULL; M.on = 0; M.dcm_size = 0; M.kind_count = M.variant_count = 0;
    amove_reset_all();
    probe_jobs_clear();   /* #122: a job holds the old map's rows */
}

const bipmove_bsp_t *amove_world_bsp(void) { return M.on ? M.bsp : NULL; }

/* The kind rows and the variant table out of the .dcm phys section. 0 ok. */
static int read_rows(void) {
    const bipmove_bsp_t *b = M.bsp;
    if (!b->phys) return -1;
    int n = bipmove_kind_count(b);
    uint32_t row_size = rd32(b->phys + 4), variants = rd32(b->phys + 12);
    if (n < 1 || n > MAX_KINDS || variants > MAX_VARIANTS) return -1;
    size_t need = (size_t)PHYS_HEAD + PHYS_PLAYER_BYTES + (size_t)n * row_size + (size_t)variants * 8;
    if (need != b->phys_bytes) return -1;   /* strict: an older .dcm (no variant table, a different layout) is refused, not guessed */
    for (int i = 0; i < n; i++)
        if (bipmove_kind_row(b, i, &M.kinds[i])) return -1;
    M.kind_count = n;
    const uint8_t *v = b->phys + PHYS_HEAD + PHYS_PLAYER_BYTES + (size_t)n * row_size;
    for (uint32_t i = 0; i < variants; i++) { M.variant_tag[i] = rd32(v + 8 * i); M.variant_unit[i] = rd32(v + 8 * i + 4); }
    M.variant_count = (int)variants;
    if (bipmove_kind_by_tag(b, rd32(b->phys + 8), &M.player))   /* the matg player unit; a file without its row: the cyborg's numbers */
        bipmove_kind_default(&M.player, 0.2f);
    return 0;
}

int amove_load(const char *dcm_path) {
    amove_unload();
    dce_memset(&probe_total, 0, sizeof probe_total);   /* I2: the divergence report is per load */
    if (!M.enabled) return -1;
    const uint32_t *nodes; const float *planes; uint32_t node_count, plane_count;
    const char *why = "no collision bsp";
    int rc = -1;   /* AMOVE_LOAD_NO_RAM only for the two RAM failures below */
    char why_buf[96];
    FILE *f = NULL;
    if (coll_tables(&nodes, &node_count, &planes, &plane_count)) goto fail;
    why = "cannot open";
    if (!(f = fopen(dcm_path, "rb"))) goto fail;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (heap_probe && n > 64) {   /* RAM short -> the old mover, not an allocation that wins against the loads that come after it */
        /* the scratch is one block all holders share: objcoll_load_features (scenery parts, campaign load) already holds it on a10 a30 a50 b30, and amove_unload above released the mover's own
         * share, so a resident scratch costs this load nothing; only the first holder allocates it */
        size_t scratch = bipmove_scratch_users() ? 0 : bipmove_scratch_bytes();
        size_t need = (size_t)n + sizeof *M.bsp + bipmove_cache_bytes(BIPMOVE_SURF_SLOTS, BIPMOVE_LEAF_SLOTS) + scratch + AMOVE_RAM_RESERVE, have = heap_probe();
        if (have < need) {
            snprintf(why_buf, sizeof why_buf, "RAM short: %lu KB free, needs %lu KB incl. a %lu KB reserve", (unsigned long)(have >> 10), (unsigned long)(need >> 10), (unsigned long)(AMOVE_RAM_RESERVE >> 10));
            why = why_buf;
            rc = AMOVE_LOAD_NO_RAM;
            goto fail;
        }
    }
    why = "out of memory";
    M.blob = n > 64 ? AM_ALLOC32((size_t)n) : NULL;
    M.bsp = AM_ALLOC32(sizeof *M.bsp);
    if ((n > 64 && !M.blob) || !M.bsp) { rc = AMOVE_LOAD_NO_RAM; goto fail; }   /* a tiny .dcm has no blob to allocate: that is not a RAM failure */
    why = "read failed";
    if (fread(M.blob, 1, (size_t)n, f) != (size_t)n) goto fail;
    fclose(f); f = NULL;
    M.dcm_size = (size_t)n;
    why = "bad or stale .dcm (rebuild with tools/assets/convert_collision.py)";
    if (bipmove_init_tables(M.bsp, nodes, node_count, planes, plane_count, M.blob, (size_t)n)) goto fail;
    why = "no biped rows / variant table";
    if (read_rows()) { bipmove_free(M.bsp); goto fail; }
    bipmove_kind_default(&M.fallback, 0.2f);
    M.on = 1;
    amove_total_moves = amove_total_resets = amove_total_repair_failed = 0;
    return 0;
fail:
    if (f) fclose(f);
    free(M.bsp); free(M.blob);
    M.bsp = NULL; M.blob = NULL; M.on = 0;
    printf("OpenCE mover off (%s): %s - old mover\n", dcm_path, why);
    return rc;
}

/* The biped row of an actor: its variant's unit tag (actors.c actor_customize_unit takes the variant's unit), else the first row of its GP kind, else a plain sphere.
 * *how: 0 by the variant, 1 by the GP kind, 2 the plain sphere. */
static const bipmove_kind_t *pick_kind(uint32_t variant, unsigned gp_kind, int *how) {
    if (variant != GP_INVALID_ID) {
        for (int i = 0; i < M.variant_count; i++)
            if (M.variant_tag[i] == variant)
                for (int k = 0; k < M.kind_count; k++)
                    if (M.kinds[k].tag_index == M.variant_unit[i]) { *how = 0; return &M.kinds[k]; }
    }
    const bipmove_kind_t *any = NULL;
    for (int k = 0; k < M.kind_count; k++) {
        if (M.kinds[k].gp_kind != gp_kind || (M.kinds[k].biped_flags & BIPMOVE_KIND_USES_PLAYER_PHYSICS)) continue;
        if (M.kinds[k].collision_radius >= AMOVE_WALKER_RADIUS) { *how = 1; return &M.kinds[k]; }   /* the first row that is a walker: in a30 the first CREW row is the pilot (radius 0), in b40 Cortana (0.03) */
        if (!any) any = &M.kinds[k];
    }
    if (any) { *how = 1; return any; }
    *how = 2;
    return &M.fallback;
}
static const bipmove_kind_t *kind_of(uint32_t variant, unsigned gp_kind) {
    int how;
    const bipmove_kind_t *k = pick_kind(variant, gp_kind, &how);
    frame.fallback_rows += how != 0;
    return k;
}
int amove_row(uint32_t variant_tag, unsigned gp_kind, bipmove_kind_t *out) {
    int how = 2;
    if (!M.on) return -1;
    const bipmove_kind_t *k = pick_kind(variant_tag, gp_kind, &how);
    if (out) *out = *k;
    return how;
}

/* biped_update_moving's input for a walking body: the world step rotated into the facing frame (forward, sideways); bipeds.c:3762 REAL_MAX acceleration while on the ground. */
static void build_input(bipmove_input_t *in, const bipmove_actor_t *st, const amove_body_t *who, const float delta[3]) {
    bipmove_input_default(in);
    shz_sincos_t sc = shz_sincosf(who->yaw);
    in->forward[0] = in->aiming[0] = sc.cos;
    in->forward[1] = in->aiming[1] = sc.sin;
#if DCE_MULTIPLAYER
    if (who->pitch != 0.0f) {   /* #227 CLIMB: on a climbable wall the move is the aim projected on it (bipeds.c:2503-2531): a level aim into the ladder goes nowhere */
        const shz_vec3_t a = shz_vec3_from_sincos(sc, shz_sincosf(who->pitch));
        in->aiming[0] = a.x; in->aiming[1] = a.y; in->aiming[2] = a.z;
    }
#endif
    shz_vec2_t md = shz_vec2_dot2(shz_vec2_init(delta[0], delta[1]), shz_vec2_init(sc.cos, sc.sin), shz_vec2_init(-sc.sin, sc.cos));   /* the world step in the facing frame: (forward, sideways) */
    in->movement_desired[0] = md.x;
    in->movement_desired[1] = md.y;
    in->movement_desired[2] = 0.0f;
    if (!st->airborne && !st->slipping) in->acceleration_maximum = BIPMOVE_REAL_MAX;
    in->airborne_acceleration_maximum = 0.0f;
    in->flags = who->dead ? BIPMOVE_IN_DEAD : 0;
}

static int blocked_by_wall(const bipmove_physics_t *p, const bipmove_kind_t *k) {
    for (int i = 0; i < p->hit_count; i++)
        if (p->hits[i].plane.n[2] < k->minimum_normal_k) return 1;
    return 0;
}

static int differs(const float a[3], const float b[3]) {
    return shz_fabsf(a[0] - b[0]) > 1.0e-5f || shz_fabsf(a[1] - b[1]) > 1.0e-5f || shz_fabsf(a[2] - b[2]) > 1.0e-5f;
}

/* A body whose sphere centre is inside solid (the feet under the floor) has no feature to push it out and falls through the world. First OpenCE's own repair,
 * collision_fix_pill (bipmove_fix_pill: the 17 offsets at two radii, the first free one that rests on a floor); when no offset is free (a floor thicker than two radii
 * above the feet) the body is raised in steps of one radius until the centre is free, at most AMOVE_LIFT_MAX (the spawn rows put the feet 0.15-0.3 wu under the floor).
 * Nothing happens for a free body. "Solid" is collision_fix_pill's own test (collisions.c:1038 collision_features_test_point and collision_test_point: the structure AND the objects), so a
 * body whose centre is inside a prop's hull is repaired too (K2-C4; the structure alone was all this tested before). */
#define AMOVE_LIFT_MAX 1.0f
static int solid_at(const float p[3]) { return bipmove_point_solid(M.bsp, p) || bipmove_objects_point_solid(p); }
static void lift_out_of_solid(const bipmove_kind_t *k, float pos[3]) {
    float r = k->collision_radius, c[3] = { pos[0], pos[1], pos[2] + r }, fixed[3];
    if (!solid_at(c)) return;
    if (bipmove_fix_pill(M.bsp, c, 2.0f * r, 0.0f, r, fixed) && !solid_at(fixed)) {
        pos[0] = fixed[0]; pos[1] = fixed[1]; pos[2] = fixed[2] - r;
        return;
    }
    for (float up = r; up <= AMOVE_LIFT_MAX; up += r) {
        float q[3] = { c[0], c[1], c[2] + up };
        if (!solid_at(q)) { pos[2] += up; return; }
    }
}

/* biped_new for a body that appears or was put somewhere: ground plane depths_of_hell, not airborne; a climbs_anything biped finds its support surface (bipeds.c:4173). */
static void start_state(body_t *b, const bipmove_kind_t *k, float pos[3]) {
    bipmove_actor_init(&b->st);
    b->fell = 0;
    lift_out_of_solid(k, pos);
    if (k->biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) bipmove_actor_find_support(M.bsp, &b->st, k, pos);
}

/* A step (or a velocity) that is NaN or beyond any world is no step: OpenCE never sees one, and the float would poison the body's position for good. */
static int finite_step(float a, float b) { return shz_fabsf(a) < 1.0e6f && shz_fabsf(b) < 1.0e6f; }

static float free_xy(const bipmove_plane_t *plane, const float d[2], const bipmove_kind_t *k, float length);

static int hens_try_fast_step(hens_body_t *h, body_t *b, const bipmove_kind_t *k, float pos[3], const float delta[3]) {
    if (!h->valid || h->ticks_left == 0u) return 0;
    float step_len = shz_vec2_magnitude(shz_vec2_init(delta[0], delta[1]));
    if (step_len < 1.0e-5f) {
        h->ticks_left--;
        b->st.velocity[0] = b->st.velocity[1] = b->st.velocity[2] = 0.0f;
        hens_stat.steps_fast++;
        return 1;
    }
    if (step_len > h->dist_left) { h->valid = 0; return 0; }
    float inv_len = shz_invf(step_len);
    shz_vec2_t sdir_v = shz_vec2_init(delta[0] * inv_len, delta[1] * inv_len);
    float sdir[2] = { sdir_v.x, sdir_v.y };
    float eff_xy = free_xy(&b->st.ground_plane, sdir, k, step_len);
    float dx = sdir[0] * eff_xy, dy = sdir[1] * eff_xy;
    float dz = shz_divf(-(h->plane_n[0] * dx + h->plane_n[1] * dy), h->plane_n[2]);
    float nxt[3] = { pos[0] + dx, pos[1] + dy, pos[2] + dz };
    shz_vec2_t off = shz_vec2_init(nxt[0] - h->origin[0], nxt[1] - h->origin[1]);
    shz_vec2_t hdir = shz_vec2_init(h->dir[0], h->dir[1]);
    float align = shz_vec2_dot(sdir_v, hdir);
    float along = shz_vec2_dot(off, hdir);
    float lat = shz_fabsf(shz_vec2_cross(hdir, off));
    int inside = align >= 0.96f && along >= 0.0f && lat <= 0.05f;
    if (!inside) { h->valid = 0; return 0; }
    if (hens_grid_get(nxt, NULL) == HENS_CELL_BLOCKED) {
        hens_stat.grid_blocked++;
        h->valid = 0;
        return 0;
    }
#ifdef HENS_VERIFY_WALL
    {
        coll_trace_t wt;
        float r = k->collision_radius;
        float ha[3] = { pos[0], pos[1], pos[2] + r + 0.02f }, hb[3] = { nxt[0], nxt[1], nxt[2] + r + 0.02f };
        if (coll_trace(ha, hb, r, &wt))
            hens_stat.wall_through++;
    }
#endif
    pos[0] = nxt[0]; pos[1] = nxt[1]; pos[2] = nxt[2];
    b->st.velocity[0] = dx; b->st.velocity[1] = dy; b->st.velocity[2] = dz;
    h->dist_left -= eff_xy;
    h->ticks_left--;
    hens_stat.steps_fast++;
    return 1;
}

static inline int hens_trace(const float a[3], const float b[3], float r, coll_trace_t *t) {
    return fast_ai_on ? coll_trace_fast_ai(a, b, r, t) : coll_trace(a, b, r, t);
}

static void hens_refresh_corridor(hens_body_t *h, const body_t *b, const bipmove_kind_t *k, const float pos[3], const float delta[3]) {
    h->valid = 0;
    if (h->cooldown > 0u) { h->cooldown--; return; }
    if (b->st.airborne || b->st.slipping || b->st.ground_plane.n[2] < 0.85f) {
        hens_grid_stamp(pos, HENS_CELL_BLOCKED);
        h->cooldown = HENS_FAIL_COOLDOWN;
        return;
    }
    const float *gn = b->st.ground_plane.n;
    hens_grid_stamp(pos, HENS_CELL_CLEAR);
    float step_len = shz_vec2_magnitude(shz_vec2_init(delta[0], delta[1]));
    if (step_len < 1.0e-4f) {
        h->origin[0] = pos[0]; h->origin[1] = pos[1]; h->origin[2] = pos[2];
        h->dir[0] = 1.0f; h->dir[1] = 0.0f;
        h->plane_n[0] = gn[0]; h->plane_n[1] = gn[1]; h->plane_n[2] = gn[2];
        h->dist_left = 0.0f; h->ticks_left = 6u; h->valid = 1u;
        return;
    }
    float inv_len = shz_invf(step_len);
    shz_vec2_t dv = shz_vec2_init(delta[0] * inv_len, delta[1] * inv_len);
    float d[2] = { dv.x, dv.y };
    float dz_unit = shz_divf(-shz_vec2_dot(shz_vec2_init(gn[0], gn[1]), dv), gn[2]);
    float p_mid[3] = { pos[0] + d[0] * 0.5f, pos[1] + d[1] * 0.5f, pos[2] + dz_unit * 0.5f };
    float p_far[3] = { pos[0] + d[0] * 1.0f, pos[1] + d[1] * 1.0f, pos[2] + dz_unit * 1.0f };
    float z_mid = 0.0f, z_far = 0.0f;
    int g_mid = hens_grid_get(p_mid, &z_mid);
    int g_far = hens_grid_get(p_far, &z_far);
    if (g_mid == HENS_CELL_BLOCKED) { hens_stat.grid_blocked++; h->cooldown = HENS_FAIL_COOLDOWN; return; }
    coll_trace_t tr;
    float a[3], e[3];
    /* Grid shortcut: both ahead cells CLEAR at matching z, STILL verify a sphere sweep (radius + 0.06 >= body edge at lat<=0.05) + knee ray */
    const float sweep_r = k->collision_radius + 0.06f;
    const float sweep_z = sweep_r + 0.02f;   /* bottom of swept sphere clears flat floor by 0.02 wu */
    if (g_mid == HENS_CELL_CLEAR && g_far == HENS_CELL_CLEAR &&
        shz_fabsf(z_mid - pos[2]) < 0.03f && shz_fabsf(z_far - pos[2]) < 0.03f) {
        float g_len = 0.85f + 0.08f;
        a[0] = pos[0]; a[1] = pos[1]; a[2] = pos[2] + sweep_z;
        e[0] = a[0] + d[0] * g_len; e[1] = a[1] + d[1] * g_len; e[2] = a[2] + dz_unit * g_len;
        hens_stat.rays_cast++;
        if (hens_trace(a, e, sweep_r, &tr)) {
            float bh[3] = { a[0] + d[0] * (tr.fraction * g_len), a[1] + d[1] * (tr.fraction * g_len), pos[2] };
            hens_grid_stamp(bh, HENS_CELL_BLOCKED);
            h->cooldown = HENS_FAIL_COOLDOWN;
            return;
        }
        a[2] = pos[2] + 0.12f;
        e[2] = a[2] + dz_unit * g_len;
        hens_stat.rays_cast++;
        if (hens_trace(a, e, 0.0f, &tr)) {
            float bh[3] = { a[0] + d[0] * (tr.fraction * g_len), a[1] + d[1] * (tr.fraction * g_len), pos[2] };
            hens_grid_stamp(bh, HENS_CELL_BLOCKED);
            h->cooldown = HENS_FAIL_COOLDOWN;
            return;
        }
        hens_stat.grid_hits++;
        h->origin[0] = pos[0]; h->origin[1] = pos[1]; h->origin[2] = pos[2];
        h->dir[0] = d[0]; h->dir[1] = d[1];
        h->plane_n[0] = gn[0]; h->plane_n[1] = gn[1]; h->plane_n[2] = gn[2];
        h->dist_left = 0.85f; h->ticks_left = 12u; h->valid = 1u;
        return;
    }
    /* Hens-eyes look-ahead: 1 sphere sweep ahead (radius + 0.06, covers body edge at lat<=0.05) + 1 knee ray + progressive down rays */
    float d_min = HENS_LOOK_LEN;
    a[0] = pos[0]; a[1] = pos[1]; a[2] = pos[2] + sweep_z;
    e[0] = pos[0] + d[0] * HENS_LOOK_LEN; e[1] = pos[1] + d[1] * HENS_LOOK_LEN; e[2] = a[2] + dz_unit * HENS_LOOK_LEN;
    hens_stat.rays_cast++;
    if (hens_trace(a, e, sweep_r, &tr)) {
        float dh = tr.fraction * HENS_LOOK_LEN;
        if (dh < d_min) d_min = dh;
    }
    if (d_min < 0.35f) {
        float bh[3] = { pos[0] + d[0] * d_min, pos[1] + d[1] * d_min, pos[2] + dz_unit * d_min };
        hens_grid_stamp(bh, HENS_CELL_BLOCKED);
        h->cooldown = HENS_FAIL_COOLDOWN;
        return;
    }
    a[2] = pos[2] + 0.12f;
    e[2] = a[2] + dz_unit * d_min;
    e[0] = pos[0] + d[0] * d_min; e[1] = pos[1] + d[1] * d_min;
    hens_stat.rays_cast++;
    if (hens_trace(a, e, 0.0f, &tr)) {
        float dh = tr.fraction * d_min;
        if (dh < d_min) d_min = dh;
    }
    if (d_min < 0.35f) {
        float bh[3] = { pos[0] + d[0] * d_min, pos[1] + d[1] * d_min, pos[2] + dz_unit * d_min };
        hens_grid_stamp(bh, HENS_CELL_BLOCKED);
        h->cooldown = HENS_FAIL_COOLDOWN;
        return;
    }

    float d_safe = d_min - 0.10f;
    if (d_safe < 0.25f) { h->cooldown = HENS_FAIL_COOLDOWN; return; }
    float max_safe = gn[2] >= 0.96f ? HENS_MAX_SAFE : 1.35f;
    if (d_safe > max_safe) d_safe = max_safe;
    float d_ok = 0.0f;
    for (int di = 1; di <= 3; di++) {
        float dist = 0.70f * (float)di;
        if (dist > d_safe) dist = d_safe;
        float z_exp = pos[2] + dz_unit * dist;
        a[0] = pos[0] + d[0] * dist; a[1] = pos[1] + d[1] * dist; a[2] = z_exp + 0.25f;
        e[0] = a[0]; e[1] = a[1]; e[2] = z_exp - 0.18f;
        hens_stat.rays_cast++;
        if (!hens_trace(a, e, 0.0f, &tr) || shz_vec3_dot(shz_vec3_init(tr.normal[0], tr.normal[1], tr.normal[2]), shz_vec3_init(gn[0], gn[1], gn[2])) < 0.995f) break;
        float z_hit = a[2] + tr.fraction * (e[2] - a[2]);
        if (shz_fabsf(z_hit - z_exp) > 0.035f) break;
        float sp[3] = { a[0], a[1], z_hit };
        hens_grid_stamp(sp, HENS_CELL_CLEAR);
        d_ok = dist;
        if (dist >= d_safe) break;
    }
    if (d_ok < 0.25f) { h->cooldown = HENS_FAIL_COOLDOWN; return; }
    d_safe = d_ok;
    h->origin[0] = pos[0]; h->origin[1] = pos[1]; h->origin[2] = pos[2];
    h->dir[0] = d[0]; h->dir[1] = d[1];
    h->plane_n[0] = gn[0]; h->plane_n[1] = gn[1]; h->plane_n[2] = gn[2];
    h->dist_left = d_safe;
    h->ticks_left = HENS_MAX_TICKS;
    h->valid = 1u;
}

int amove_step(unsigned body, const amove_body_t *who, uint32_t now, float pos[3], const float delta_in[3]) {
    if (!M.on || body >= AMOVE_BODIES) return 0;
    body_t *b = &bodies[body];
#if DCE_MULTIPLAYER
    if (b->valid && b->kind_gp == AMOVE_HUMAN_KIND) return 1;   /* owned by the human tick, not AI */
#endif
    const float none[3] = { 0.0f, 0.0f, 0.0f }, *delta = finite_step(delta_in[0], delta_in[1]) ? delta_in : none;
    const bipmove_kind_t *k = kind_of(who->variant_tag, who->kind);
    b->flying = (k->biped_flags & BIPMOVE_KIND_FLYING) != 0;
    if (!b->valid || b->id != who->id || b->variant != who->variant_tag || b->kind_gp != who->kind || differs(b->last, pos)) {
        start_state(b, k, pos);
        ai_entry[body].valid = 0;
        hens_bodies[body].valid = 0;
        b->id = who->id; b->variant = who->variant_tag; b->kind_gp = who->kind; b->valid = 1;
        frame.resets++; amove_total_resets++;
    }
    const int hens_ok = hens_ai_on && !who->dead && !b->flying && !(k->biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) && !b->st.airborne && !b->st.slipping;
    if (hens_ok && hens_try_fast_step(&hens_bodies[body], b, k, pos, delta)) {
        dce_memcpy(b->last, pos, sizeof b->last);
        b->stamp = now;
        frame.moves++; amove_total_moves++;
        return 0;
    }
    bipmove_input_t in;
    build_input(&in, &b->st, who, delta);
    bipmove_physics_t step;
    float origin[3] = { pos[0], pos[1], pos[2] };
    if (fast_ai_on) bipmove_set_ai_fast(M.bsp, 1, &ai_entry[body], 0, NULL, 0.0f);
    bipmove_actor_step(M.bsp, &b->st, k, &in, origin, &step);
    if (fast_ai_on) bipmove_set_ai_fast(NULL, 0, NULL, 0, NULL, 0.0f);
    dce_memcpy(pos, origin, sizeof origin);
    dce_memcpy(b->last, origin, sizeof origin);
    b->stamp = now;
    if (!who->dead && !(k->biped_flags & (BIPMOVE_KIND_FLYING | BIPED_IMMUNE_TO_FALLING_DAMAGE)) && b->st.velocity[2] < -AMOVE_FALL_LIMIT) b->fell = 1;   /* bipeds.c:838-851 */
    frame.moves++; amove_total_moves++;
    int wall = blocked_by_wall(&step, k);
    if (hens_ai_on) {
        hens_stat.steps_full++;
        if (wall || !hens_ok) {
            hens_bodies[body].valid = 0;
            if (wall) hens_grid_stamp(pos, HENS_CELL_BLOCKED);
        } else {
            hens_refresh_corridor(&hens_bodies[body], b, k, pos, delta);
        }
    }
    return wall;
}

/* The horizontal distance a free step of `length` makes from this ground plane heading `d` (unit): bipeds.c:2468 aligns the motion with the plane (direction d, k = -(d . n_xy) / n_z,
 * normalised) and :2536-2551 scales the speed by the row's downhill / uphill factor at that direction's k. The mover keeps its speed ALONG the slope, so its xy progress is
 * smaller than the step on any slope: the probe must compare with this, not with the step. */
static float free_xy(const bipmove_plane_t *plane, const float d[2], const bipmove_kind_t *k, float length) {
    float nz = plane->n[2];
    if (!(nz > REAL_EPSILON)) return length;
    float kz = shz_divf(-shz_vec2_dot(shz_vec2_init(d[0], d[1]), shz_vec2_init(plane->n[0], plane->n[1])), nz);
    float inv = shz_inv_sqrtf(1.0f + kz * kz), up = kz * inv, scale = 1.0f;
    if (up <= k->downhill_k1) scale = k->downhill_velocity_scale;
    else if (up < k->downhill_k0) scale = shz_divf((up - k->downhill_k0) * (k->downhill_velocity_scale - 1.0f), k->downhill_k1 - k->downhill_k0) + 1.0f;
    else if (up >= k->uphill_k1) scale = k->uphill_velocity_scale;
    else if (up > k->uphill_k0) scale = shz_divf((up - k->uphill_k0) * (k->uphill_velocity_scale - 1.0f), k->uphill_k1 - k->uphill_k0) + 1.0f;
    return length * inv * scale;
}

/* #122 (a50 boots: a probe costs ~1.5 ms a mover call on the Dreamcast, cold cache, so a 24 chunk walk is ~38 ms): the probe as a job that can stop after any mover call and go on later.
 * probe_mover is probe_start + probe_run (no limit) + probe_finish: the same calls in the same order, the same answer to the bit. The AI's position pick and stuck detour run
 * theirs a few calls a tick (amove_probe_job_*). */
enum { PJ_STEP, PJ_FALL, PJ_DONE };
typedef struct {
    body_t tmp;
    amove_body_t who;
    const bipmove_kind_t *k;
    float p[3], start[2], delta[2], before[3], chunk[3], heading[2];
    float length, chunk_length, covered, ground_z, progress, reach;
    int steps, i, blocked, fall_left, work, climber;
    uint8_t phase, finish, live;
    bipmove_entry_t tmp_entry;
    uint32_t probe_root;
    float probe_anchor[3], probe_clear;
} probe_job_t;

/* 1: the job needs probe_run (and probe_finish); 0: answered at once (j->blocked, j->reach; the position unchanged) */
static int probe_start(probe_job_t *j, const amove_body_t *who, const float pos[3], const float delta[3]) {
    j->reach = 1.0f; j->blocked = 0; j->phase = PJ_DONE; j->finish = 0;
    dce_memcpy(j->p, pos, sizeof j->p);
    if (!M.on) return 0;
    float length = shz_vec2_magnitude(shz_vec2_init(delta[0], delta[1]));   /* zero-safe: shz_sqrtf inside (tests/test_zero_vector.py) */
    if (!(length < 1.0e30f)) { j->reach = 0.0f; j->blocked = 1; return 0; }   /* NaN or infinite: nothing to walk (and (int)(length / step) would be undefined) */
    if (length < 1.0e-6f) return 0;
    j->who = *who;
    j->k = kind_of(who->variant_tag, who->kind);
    j->climber = (j->k->biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) != 0;
    dce_memset(&j->tmp, 0, sizeof j->tmp);
    j->start[0] = pos[0]; j->start[1] = pos[1];
    j->delta[0] = delta[0]; j->delta[1] = delta[1];
    start_state(&j->tmp, j->k, j->p);   /* biped_new's state: only a climbs_anything row finds its floor first (bipeds.c:4173); a normal biped finds it in its first steps */
    frame.probes++;
    float want = length / AMOVE_PROBE_STEP;
    j->steps = want >= (float)AMOVE_PROBE_MAX_STEPS ? AMOVE_PROBE_MAX_STEPS : (int)want + 1;   /* a long delta widens the chunk instead of costing more steps */
    j->chunk[0] = shz_divf(delta[0], (float)j->steps); j->chunk[1] = shz_divf(delta[1], (float)j->steps); j->chunk[2] = 0.0f; j->chunk_length = shz_divf(length, (float)j->steps);
    j->heading[0] = shz_divf(delta[0], length); j->heading[1] = shz_divf(delta[1], length); j->covered = 0.0f; j->ground_z = j->p[2];
    j->length = length;
    j->fall_left = AMOVE_PROBE_FALL_TICKS; j->work = 0; j->i = 0;   /* work: mover calls so far (AMOVE_PROBE_WORK_CAP) */
    j->tmp_entry.valid = 0;
    j->probe_root = 0;
    j->probe_clear = 0.0f;
    j->probe_anchor[0] = pos[0] + 0.5f * delta[0];
    j->probe_anchor[1] = pos[1] + 0.5f * delta[1];
    j->probe_anchor[2] = pos[2] + j->k->collision_radius;
    if (fast_ai_on) {
        float r_probe = 0.5f * length + j->k->collision_radius + 0.0625f + 0.8f;
        j->probe_root = bipmove_prefix_sphere(M.bsp, j->probe_anchor, r_probe, &j->probe_clear);
    }
    j->phase = PJ_STEP; j->finish = 1;
    return 1;
}

/* Runs the job for at most `budget` mover calls (< 0: to its end). Returns the calls made. */
static int probe_run(probe_job_t *j, int budget) {
    const bipmove_kind_t *k = j->k;
    float *p = j->p;
    bipmove_physics_t step;
    int used = 0;
    while (j->phase != PJ_DONE && (budget < 0 || used < budget)) {
        if (j->phase == PJ_STEP) {
            if (j->i >= j->steps) { j->phase = PJ_DONE; break; }
            if (j->work >= AMOVE_PROBE_WORK_CAP) { j->blocked = 1; frame.probe_capped++; j->phase = PJ_DONE; break; }   /* #122: out of work, blocked where it got */
            dce_memcpy(j->before, p, sizeof j->before);
            float expected = j->climber ? j->chunk_length : free_xy(&j->tmp.st.ground_plane, j->heading, k, j->chunk_length);
            bipmove_input_t in;
            build_input(&in, &j->tmp.st, &j->who, j->chunk);
            if (fast_ai_on) bipmove_set_ai_fast(M.bsp, 1, &j->tmp_entry, j->probe_root, j->probe_anchor, j->probe_clear);
            bipmove_actor_step(M.bsp, &j->tmp.st, k, &in, p, &step);
            if (fast_ai_on) bipmove_set_ai_fast(NULL, 0, NULL, 0, NULL, 0.0f);
            frame.probe_steps++; j->work++; used++;
            /* Progress ALONG the walk, not the xy length: a wall met at a glancing angle slides the body sideways at most of its speed, and a length
             * counted that slide as progress, so the steering's corner skip took a straight line through a door jamb for walkable (a10 cryo tech: the
             * portal of the open door was skipped and he hugged the bay wall toward the closed door instead) */
            float made = (p[0] - j->before[0]) * j->heading[0] + (p[1] - j->before[1]) * j->heading[1];
            float done = expected > 1.0e-6f && made > 0.0f ? shz_divf(made, expected) : 0.0f;   /* the share of this chunk the body got */
            done = shz_fminf(done, 1.0f);
            j->progress = done * j->chunk_length;
            if (done < 0.5f) { j->covered += j->progress; j->blocked = 1; j->phase = PJ_DONE; break; }   /* gameplay.c move_actor: under half its step is a thwarted move */
            if (j->tmp.st.airborne) {   /* off an edge (or a slope the 0.2 wu chunk left): it may only fall AMOVE_PROBE_DROP below the last ground. A chunk is several ticks of walking squeezed into
                                         * one step, so one downward collision_move_pill finds the floor it would land on (the mover itself would take 3-15 gravity ticks to get there): no hit inside the
                                         * room = a drop at once; a walkable floor = landed on it; a steep first hit (a lip, a bevel) is left to the mover's own gravity ticks, which slide the body off it */
                float room = p[2] - (j->ground_z - AMOVE_PROBE_DROP);
                int landed = 0;
                if (room > 0.0f) {
                    bipmove_input_t gin;
                    bipmove_input_default(&gin);
                    float base[3], height, width, down[3] = { 0.0f, 0.0f, -room }, landed_at[3], landed_velocity[3];
                    bipmove_hit_t floor_hit[1];
                    bipmove_pill(k, &gin, p, base, &height, &width);
                    frame.probe_steps++; j->work++; used++;
                    if (fast_ai_on) bipmove_set_ai_fast(M.bsp, 1, NULL, j->probe_root, j->probe_anchor, j->probe_clear);
                    int hit = bipmove_move_pill(M.bsp, base, down, height, width, 1, landed_at, landed_velocity, floor_hit) >= 1;
                    if (fast_ai_on) bipmove_set_ai_fast(NULL, 0, NULL, 0, NULL, 0.0f);
                    if (hit && floor_hit[0].plane.n[2] >= k->minimum_normal_k) {
                        p[2] += landed_at[2] - base[2];
                        j->tmp.st.airborne = 0;
                        j->tmp.st.ground_plane = floor_hit[0].plane;
                        j->tmp.st.support_surface = floor_hit[0].surface;
                        j->tmp.st.velocity[0] = j->tmp.st.velocity[1] = j->tmp.st.velocity[2] = 0.0f;
                        landed = 1;
                    } else if (hit) {
                        j->tmp.st.velocity[0] = j->tmp.st.velocity[1] = j->tmp.st.velocity[2] = 0.0f;   /* do not carry the chunk's speed (a climb's upward speed would keep the body up for ticks) */
                        j->phase = PJ_FALL;   /* the gravity ticks, below (they too stop and go on) */
                        continue;
                    }
                }
                if (!landed) {   /* a drop, not a step down: the body stays where it was */
                    dce_memcpy(p, j->before, sizeof j->before);
                    j->blocked = 1; j->phase = PJ_DONE;
                    break;
                }
            }
            j->ground_z = p[2];
            j->covered += j->progress;
            j->i++;
        } else {   /* PJ_FALL */
            if (j->tmp.st.airborne && p[2] >= j->ground_z - AMOVE_PROBE_DROP && j->fall_left > 0 && j->work < AMOVE_PROBE_WORK_CAP) {
                const float none[3] = { 0.0f, 0.0f, 0.0f };
                bipmove_input_t tin;
                build_input(&tin, &j->tmp.st, &j->who, none);
                if (fast_ai_on) bipmove_set_ai_fast(M.bsp, 1, &j->tmp_entry, j->probe_root, j->probe_anchor, j->probe_clear);
                bipmove_actor_step(M.bsp, &j->tmp.st, k, &tin, p, &step);
                if (fast_ai_on) bipmove_set_ai_fast(NULL, 0, NULL, 0, NULL, 0.0f);
                frame.probe_steps++; j->work++; used++;
                j->fall_left--;
                continue;
            }
            if (!(!j->tmp.st.airborne && p[2] >= j->ground_z - AMOVE_PROBE_DROP)) {   /* not landed: a drop, not a step down: the body stays where it was */
                dce_memcpy(p, j->before, sizeof j->before);
                j->blocked = 1; j->phase = PJ_DONE;
                break;
            }
            j->ground_z = p[2];
            j->covered += j->progress;
            j->i++;
            j->phase = PJ_STEP;
        }
    }
    return used;
}

/* The answer of a finished job: the position it got to, *reach, 1 when blocked. */
static int probe_finish(probe_job_t *j, float pos[3], float *reach) {
    if (!j->finish) { dce_memcpy(pos, j->p, sizeof j->p); if (reach) *reach = j->reach; return j->blocked; }
    const float *p = j->p;
    dce_memcpy(pos, p, sizeof j->p);
    if (reach) {   /* the share of the walk the chunks covered; the slope model is exact to a few percent on a curved floor (the plane changes inside a chunk), so a walk no chunk stopped that got 97% of it got all of it */
        float r = shz_divf(j->covered, j->length);
        /* a walk that ended off its line was pushed aside by something (a jamb, a prop): it did not get where it was sent */
        float side = shz_vec2_cross(shz_vec2_init(p[0] - j->start[0], p[1] - j->start[1]), shz_vec2_init(j->heading[0], j->heading[1]));
        side = shz_fabsf(side);
        if (side > AMOVE_PROBE_SIDE && r >= AMOVE_PROBE_SLACK) r = AMOVE_PROBE_SLACK * 0.99f;
        /* ...and one that ends within AMOVE_PROBE_SIDE of where it was sent got there (a graze along a wall that cost a few percent of the walk) */
        if (!j->blocked && shz_vec2_distance_sqr(shz_vec2_init(j->start[0] + j->delta[0], j->start[1] + j->delta[1]), shz_vec2_init(p[0], p[1])) <= AMOVE_PROBE_SIDE * AMOVE_PROBE_SIDE) r = 1.0f;
        *reach = r >= (j->blocked ? 0.999f : AMOVE_PROBE_SLACK) ? 1.0f : r;
    }
    return j->blocked;
}

static int probe_mover(const amove_body_t *who, float pos[3], const float delta[3], float *reach) {
    probe_job_t j;
    if (probe_start(&j, who, pos, delta)) probe_run(&j, -1);
    return probe_finish(&j, pos, reach);
}

static int hens_hybrid_probe_try(const bipmove_kind_t *kind, const float pos[3], const float delta[3], float out_pos[3], float *reach);

/* The job pool (AMOVE_PROBE_JOBS): started, run a few calls at a time, its answer taken once. Emptied at every load. */
static probe_job_t probe_jobs[AMOVE_PROBE_JOBS];
int amove_probe_job_start(const amove_body_t *who, const float pos[3], const float delta[3]) {
    for (int n = 0; n < AMOVE_PROBE_JOBS; n++) {
        if (probe_jobs[n].live) continue;
        if (fast_ai_on && hens_ai_on && M.on) {
            const bipmove_kind_t *k = kind_of(who->variant_tag, who->kind);
            float swept[3] = { pos[0], pos[1], pos[2] }, sr = 1.0f;
            int ans = hens_hybrid_probe_try(k, pos, delta, swept, &sr);
            if (ans >= 0) {
                probe_job_t *j = &probe_jobs[n];
                dce_memcpy(j->p, swept, sizeof j->p);
                j->reach = sr;
                j->blocked = ans;
                j->phase = PJ_DONE;
                j->finish = 0;
                j->live = 1;
                frame.probes++;
                return n;
            }
        }
        probe_start(&probe_jobs[n], who, pos, delta);
        probe_jobs[n].live = 1;
        return n;
    }
    return -1;
}
int amove_probe_job_run(int job, int budget) {
    if (job < 0 || job >= AMOVE_PROBE_JOBS || !probe_jobs[job].live) return 0;
    return probe_run(&probe_jobs[job], budget);
}
int amove_probe_job_done(int job) { return job >= 0 && job < AMOVE_PROBE_JOBS && probe_jobs[job].live && probe_jobs[job].phase == PJ_DONE; }
int amove_probe_job_take(int job, float pos[3], float *reach) {
    if (!amove_probe_job_done(job)) { if (reach) *reach = 1.0f; return 0; }
    probe_jobs[job].live = 0;
    return probe_finish(&probe_jobs[job], pos, reach);
}
void amove_probe_job_drop(int job) { if (job >= 0 && job < AMOVE_PROBE_JOBS) probe_jobs[job].live = 0; }
static void probe_jobs_clear(void) { for (int n = 0; n < AMOVE_PROBE_JOBS; n++) probe_jobs[n].live = 0; }

/* F-AI-FAST-COLL + F-AI-HENS-EYES: grid-assisted + stair-safe hybrid BSP-ray probe.
 * Returns 0 (clear), 1 (blocked), or -1 (ambiguous -> caller falls back to exact probe_mover / probe_start). */
static int hens_hybrid_probe_try(const bipmove_kind_t *kind, const float pos[3], const float delta[3], float out_pos[3], float *reach) {
    float len = shz_vec2_magnitude(shz_vec2_init(delta[0], delta[1]));
    if (!(len < 1.0e30f)) { dce_memcpy(out_pos, pos, 12); *reach = 0.0f; return 1; }
    if (len < 1.0e-6f) { dce_memcpy(out_pos, pos, 12); *reach = 1.0f; return 0; }
    if (kind->biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) return -1;
    float inv_len = shz_invf(len);
    float fx = delta[0] * inv_len, fy = delta[1] * inv_len;
    float lx = -fy, ly = fx;
    float r = kind->collision_radius;
    /* Grid-assisted fast-clear: if every 0.5 wu cell along segment is HENS_CELL_CLEAR at matching z,
     * verify with 1 sphere sweep (radius = r + 0.02) + 1 knee ray (2 traces instead of 10 rays / 24 mover calls). */
    if (hens_ai_on && len <= 4.0f) {
        int n_chk = len > 1.5f ? 4 : (len > 0.75f ? 3 : 2);
        int all_clear = 1;
        float end_z = pos[2];
        for (int s = 1; s <= n_chk; s++) {
            float u = shz_divf((float)s, (float)n_chk);
            float sp[3] = { shz_fmaf(delta[0], u, pos[0]), shz_fmaf(delta[1], u, pos[1]), pos[2] };
            float gz = 0.0f;
            if (hens_grid_get(sp, &gz) != HENS_CELL_CLEAR || shz_fabsf(gz - pos[2]) > 0.03f) { all_clear = 0; break; }
            end_z = gz;
        }
        if (all_clear) {
            float sr = r + 0.02f;
            float sa[3] = { pos[0], pos[1], pos[2] + sr + 0.02f };
            float sb[3] = { pos[0] + delta[0], pos[1] + delta[1], sa[2] };
            float ka[3] = { pos[0], pos[1], pos[2] + 0.11f };
            float kb[3] = { pos[0] + delta[0], pos[1] + delta[1], ka[2] };
            coll_trace_t tr;
            if (!hens_trace(sa, sb, sr, &tr) && !hens_trace(ka, kb, 0.0f, &tr)) {
                out_pos[0] = pos[0] + delta[0];
                out_pos[1] = pos[1] + delta[1];
                out_pos[2] = end_z;
                *reach = 1.0f;
                return 0;
            }
        }
    }
    /* Check starting floor plane for coplanar-slope fast-clear (gated on hens_ai_on so FAST-COLL alone stays identical to f652aa4e) */
    float dz_slope = 0.0f;
    float fn0[3] = { 0.0f, 0.0f, 1.0f };
    if (hens_ai_on) {
        float sa[3] = { pos[0], pos[1], pos[2] + 0.15f }, sb[3] = { pos[0], pos[1], pos[2] - 0.15f };
        coll_trace_t dt0;
        if (hens_trace(sa, sb, 0.0f, &dt0) && dt0.normal[2] >= kind->minimum_normal_k) {
            fn0[0] = dt0.normal[0]; fn0[1] = dt0.normal[1]; fn0[2] = dt0.normal[2];
            dz_slope = shz_divf(-shz_vec2_dot(shz_vec2_init(fn0[0], fn0[1]), shz_vec2_init(delta[0], delta[1])), fn0[2]);
        }
    }
    float side_off = 0.95f * r;
    float z_low = pos[2] + 0.11f;
    float z_high = pos[2] + 0.65f;
    float offs[3] = { 0.0f, side_off, -side_off };
    coll_trace_t ht[3];
    int any_hit = 0;
    for (int i = 0; i < 3; i++) {
        float a[3] = { pos[0] + lx * offs[i], pos[1] + ly * offs[i], z_low };
        float b[3] = { a[0] + delta[0], a[1] + delta[1], z_low + dz_slope };
        if (hens_trace(a, b, 0.0f, &ht[i])) any_hit = 1;
    }
    if (ht[0].fraction < 0.999f && ht[0].normal[2] < 0.35f) {
        float ha[3] = { pos[0], pos[1], z_high };
        float hb[3] = { pos[0] + delta[0], pos[1] + delta[1], z_high + dz_slope };
        coll_trace_t hi;
        if (hens_trace(ha, hb, 0.0f, &hi) && hi.normal[2] < 0.35f &&
            shz_fabsf(hi.fraction - ht[0].fraction) * len < 0.12f) {
            float head_dot = shz_vec2_dot(shz_vec2_init(ht[0].normal[0], ht[0].normal[1]), shz_vec2_init(fx, fy));
            if (head_dot < -0.75f) {
                float rr = ht[0].fraction * len > r ? (ht[0].fraction * len - r) * inv_len : 0.0f;
                out_pos[0] = shz_fmaf(delta[0], rr, pos[0]);
                out_pos[1] = shz_fmaf(delta[1], rr, pos[1]);
                out_pos[2] = shz_fmaf(dz_slope, rr, pos[2]);
                *reach = rr;
                return 1;
            }
        }
        return -1;
    }
    if (!any_hit) {
        float z_mid = pos[2] + r + 0.12f;
        int mid_hit = 0;
        for (int i = 0; i < 3; i++) {
            float a[3] = { pos[0] + lx * offs[i], pos[1] + ly * offs[i], z_mid };
            float b[3] = { a[0] + delta[0], a[1] + delta[1], z_mid + dz_slope };
            coll_trace_t mt;
            if (hens_trace(a, b, 0.0f, &mt)) { mid_hit = 1; break; }
        }
        if (!mid_hit) {
            int n_down = len > 1.6f ? 4 : (len > 0.8f ? 3 : 2);
            int flat_ok = 1;
            float end_z = pos[2];
            for (int k = 1; k <= n_down; k++) {
                float u = shz_divf((float)k, (float)n_down);
                float exp_z = shz_fmaf(dz_slope, u, pos[2]);
                float da[3] = { shz_fmaf(delta[0], u, pos[0]), shz_fmaf(delta[1], u, pos[1]), exp_z + 0.15f };
                float db[3] = { da[0], da[1], exp_z - 0.15f };
                coll_trace_t dt;
                if (!hens_trace(da, db, 0.0f, &dt) || dt.normal[2] < kind->minimum_normal_k) { flat_ok = 0; break; }
                if (hens_ai_on && shz_vec3_dot(shz_vec3_init(dt.normal[0], dt.normal[1], dt.normal[2]), shz_vec3_init(fn0[0], fn0[1], fn0[2])) < 0.99f) { flat_ok = 0; break; }
                float fz = da[2] - 0.30f * dt.fraction;
                if (shz_fabsf(fz - exp_z) > 0.05f) { flat_ok = 0; break; }
                end_z = fz;
            }
            if (flat_ok) {
                out_pos[0] = pos[0] + delta[0];
                out_pos[1] = pos[1] + delta[1];
                out_pos[2] = end_z;
                if (hens_ai_on && fn0[2] >= 0.96f) hens_grid_stamp(out_pos, HENS_CELL_CLEAR);
                *reach = 1.0f;
                return 0;
            }
        }
    }
    return -1;
}

/* F-AI-FAST-COLL (I2 hybrid BSP-ray probe, AI only): fast-clear on flat walkable floor, fast-block on clear head-on vertical walls;
 * stairs, ramps, lips, drops and climbs_anything fall back to exact probe_mover (0 % stair divergence on a10a + c10 interiors). */
int amove_hybrid_sweep_probe(const bipmove_kind_t *kind, const float pos[3], const float delta[3], float out_pos[3], float *reach) {
    int ans = hens_hybrid_probe_try(kind, pos, delta, out_pos, reach);
    if (ans >= 0) return ans;
    dce_memcpy(out_pos, pos, 12);
    amove_body_t fallback_who = { .id = 0, .variant_tag = GP_INVALID_ID, .kind = (uint8_t)kind->gp_kind, .dead = 0, .yaw = shz_atan2f(delta[1], delta[0]) };
    const amove_body_t *w = g_sweep_who ? g_sweep_who : &fallback_who;
    return probe_mover(w, out_pos, delta, reach);
}

/* I2: the mover walk (OLD), the sweep (SWEEP) or both (COMPARE: the mover's answer, the sweep's counted against it). */
int amove_probe_reach(const amove_body_t *who, float pos[3], const float delta[3], float *reach) {
    g_sweep_who = who;
    const int mode = amove_probe_mode();
    if (mode == AMOVE_PROBE_OLD && fast_ai_on && M.on) {
        const bipmove_kind_t *k = kind_of(who->variant_tag, who->kind);
        float swept[3] = { pos[0], pos[1], pos[2] }, sweep_reach = 1.0f;
        frame.probes++;
        int blocked = amove_hybrid_sweep_probe(k, pos, delta, swept, &sweep_reach);
        dce_memcpy(pos, swept, sizeof swept);
        if (reach) *reach = sweep_reach;
        return blocked;
    }
    if (mode == AMOVE_PROBE_OLD || !M.on) return probe_mover(who, pos, delta, reach);
    const bipmove_kind_t *k = kind_of(who->variant_tag, who->kind);
    float swept[3] = { pos[0], pos[1], pos[2] }, sweep_reach = 1.0f;
    if (mode == AMOVE_PROBE_SWEEP) {
        frame.probes++;
        int blocked = sweep_probe(k, pos, delta, swept, &sweep_reach);
        dce_memcpy(pos, swept, sizeof swept);
        if (reach) *reach = sweep_reach;
        return blocked;
    }
    const float start[3] = { pos[0], pos[1], pos[2] }, start_z = pos[2];
    float mover_reach = 1.0f;
    int blocked = probe_mover(who, pos, delta, &mover_reach);
    int swept_blocked = sweep_probe(k, start, delta, swept, &sweep_reach);
    float rise = pos[2] - start_z, dr = mover_reach - sweep_reach;
    int stair = rise > AMOVE_PROBE_STAIR_RISE || rise < -AMOVE_PROBE_STAIR_RISE;
    int diverged = blocked != swept_blocked || dr > AMOVE_PROBE_DIVERGE_REACH || dr < -AMOVE_PROBE_DIVERGE_REACH;
    frame.probe_compared++; probe_total.compared++;
    frame.probe_diverged += (uint32_t)diverged; probe_total.diverged += (uint32_t)diverged;
    frame.probe_stair_legs += (uint32_t)stair; probe_total.stair_legs += (uint32_t)stair;
    frame.probe_stair_diverged += (uint32_t)(stair && diverged); probe_total.stair_diverged += (uint32_t)(stair && diverged);
    if (reach) *reach = mover_reach;
    return blocked;
}

int amove_probe(const amove_body_t *who, float pos[3], const float delta[3]) { return amove_probe_reach(who, pos, delta, NULL); }

/* ---- the player ---- */

/* matg player_information and the player biped's kind row (jump velocity, crouch transition) of the loaded .dcm: 1 when the mover is on, else 0 and `out` / `kind` untouched. */
int amove_player_tags(bipmove_player_info_t *out, bipmove_kind_t *kind) {
    if (!M.on || !M.bsp || bipmove_player_info(M.bsp, out)) return 0;
    *kind = M.player;
    return 1;
}
float amove_player_radius(void) { return M.on ? M.player.collision_radius : 0.2f; }
float amove_player_height(float crouch) {
    const bipmove_kind_t *k = &M.player;
    if (!M.on) return 0.3f - 0.2f * crouch;
    return shz_lerpf(k->height_standing, k->height_crouching, crouch) - 2.0f * k->collision_radius;   /* bipeds.c:665 biped_get_physics_pill */
}
/* bipeds.c:3022 BIPMOVE_OUT_CANNOT_STAND: the exact standing pill against the features (structure AND placed scenery), not a ring sampled sphere trace. A row that is pill centred or spherical
 * has no such test (OpenCE: only a player pill), and a mover that is off answers 0 (the caller runs its own sweep then). */
int amove_player_cannot_stand(const float feet[3]) {
    const bipmove_kind_t *k = &M.player;
    if (!M.on || (k->biped_flags & (BIPMOVE_KIND_PILL_CENTERED | BIPMOVE_KIND_SPHERICAL))) return 0;
    return bipmove_cannot_stand(M.bsp, feet, k->height_standing, k->collision_radius);
}
#if DCE_MULTIPLAYER
static void player_moved_body(body_t *b, const float feet[3]) {
#else
void amove_player_moved(const float feet[3]) {
    body_t *b = &bodies[AMOVE_PLAYER_BODY];
#endif
    if (!M.on || !b->valid) return;
    b->last[0] = feet[0]; b->last[1] = feet[1]; b->last[2] = feet[2] - M.player.collision_radius;
}
/* The rest of a step the caller clipped (a door panel stopped the body): slide it along the level (and its scenery) alone, collision_move_pill without the physics around it. */
void amove_player_slide(float feet[3], const float rest[3], float crouch) {
    if (!M.on) return;
    float clipped[3], velocity[3];
    bipmove_hit_t hits[BIPMOVE_MAX_HITS];
    bipmove_move_pill(M.bsp, feet, rest, amove_player_height(crouch), M.player.collision_radius, BIPMOVE_MAX_HITS, clipped, velocity, hits);
    dce_memcpy(feet, clipped, sizeof clipped);
}
#if DCE_MULTIPLAYER
static void player_on_floor_body(body_t *b, const float normal[3]) {
#else
void amove_player_on_floor(const float normal[3]) {
    body_t *b = &bodies[AMOVE_PLAYER_BODY];
#endif
    if (!M.on || !b->valid) return;
    b->st.airborne = 0;
    b->st.velocity[0] = b->st.velocity[1] = b->st.velocity[2] = 0.0f;
    b->st.ground_plane.n[0] = normal[0]; b->st.ground_plane.n[1] = normal[1]; b->st.ground_plane.n[2] = normal[2]; b->st.ground_plane.d = 0.0f;   /* only the normal is read (bipeds.c:2468) */
    b->st.support_surface = -1;
}

/* Stop at the first contact of start -> end and slide the rest along it (up to four planes, the crease of the first two), every leg through the level too. Returns the end, and in res
 * the floor / ceiling it met. */
static void clip_walk(const float start[3], const float end_in[3], float height, float crouch, amove_sweep_fn sweep, void *user, float end[3], amove_clip_t *res) {
    float cur[3] = { start[0], start[1], start[2] }, vel[3] = { end_in[0] - start[0], end_in[1] - start[1], end_in[2] - start[2] }, planes[4][3];
    int np = 0;
    for (int bump = 0; bump < 4 && shz_vec3_magnitude_sqr(shz_vec3_init(vel[0], vel[1], vel[2])) > 1.0e-8f; bump++) {
        float to[3] = { cur[0] + vel[0], cur[1] + vel[1], cur[2] + vel[2] }, hn[3] = { 0, 0, 0 };
        float g = sweep(user, cur, to, height, hn);
        if (g >= 1.0f) { dce_memcpy(cur, to, sizeof cur); break; }
        for (int k = 0; k < 3; k++) { cur[k] = shz_fmaf(vel[k], g, cur[k]); vel[k] *= 1.0f - g; }
        if (hn[2] >= 0.7f) { if (!res->on_floor) dce_memcpy(res->floor_normal, hn, sizeof hn); res->on_floor = 1; }
        else if (hn[2] < -0.7f) res->ceiling = 1;
        if (np < 4) dce_memcpy(planes[np++], hn, sizeof hn);
        coll_clip_to_planes(vel, planes, np);
        float after[3] = { cur[0], cur[1], cur[2] };
        amove_player_slide(after, vel, crouch);
        for (int k = 0; k < 3; k++) vel[k] = after[k] - cur[k];
    }
    dce_memcpy(end, cur, sizeof cur);
}

#if DCE_MULTIPLAYER
static void player_clip_body(body_t *b, const float start[3], float feet[3], float crouch, amove_sweep_fn sweep, void *user, amove_clip_t *res) {
#else
void amove_player_clip(const float start[3], float feet[3], float crouch, amove_sweep_fn sweep, void *user, amove_clip_t *res) {
#endif
    dce_memset(res, 0, sizeof *res);
    if (!M.on) return;
    float height = amove_player_height(crouch), n[3] = { 0, 0, 0 }, mover_end[3] = { feet[0], feet[1], feet[2] };
    if (sweep(user, start, feet, height, n) >= 1.0f) return;
    clip_walk(start, mover_end, height, crouch, sweep, user, feet, res);
#if DCE_MULTIPLAYER
    player_moved_body(b, feet);
#else
    amove_player_moved(feet);
#endif
}

#if DCE_MULTIPLAYER
void amove_player_moved(const float feet[3]) { player_moved_body(&bodies[AMOVE_PLAYER_BODY], feet); }
void amove_player_on_floor(const float normal[3]) { player_on_floor_body(&bodies[AMOVE_PLAYER_BODY], normal); }
void amove_player_clip(const float start[3], float feet[3], float crouch, amove_sweep_fn sweep, void *user, amove_clip_t *res) {
    player_clip_body(&bodies[AMOVE_PLAYER_BODY], start, feet, crouch, sweep, user, res);
}
void amove_human_moved(unsigned body, uint32_t id, const float feet[3]) {
    body_t *b = human_body(body, id);
    if (b) player_moved_body(b, feet);
}
void amove_human_on_floor(unsigned body, uint32_t id, const float normal[3]) {
    body_t *b = human_body(body, id);
    if (b) player_on_floor_body(b, normal);
}
void amove_human_clip(unsigned body, uint32_t id, const float start[3], float feet[3], float crouch, amove_sweep_fn sweep, void *user, amove_clip_t *res) {
    body_t *b = human_body(body, id);
    dce_memset(res, 0, sizeof *res);
    if (b) player_clip_body(b, start, feet, crouch, sweep, user, res);
}
#endif

/* A placed player (spawn, checkpoint, vehicle exit) whose PILL overlaps a feature (the port put it there with its own sphere traces, which let a body rest up to 0.16 wu in a wall) or whose
 * lower sphere centre is inside solid (the structure or a prop's hull) would be pushed or held by the features, or, with the centre below the floor or inside a hull, find no feature to push
 * it out at all (a polygon's slab covers its front side only) and be shoved by the plane intersections of collision_move_point: K2-C4. OpenCE makes a body legal with biped_fix_position
 * (bipeds.c:1100): for each of the first 18 of its 27 fudge vectors (:554; fix_below_new_position FALSE, as players.c:2085 calls it, factor 2.0 * pill_width), the position moved by
 * factor * vector goes through collision_fix_pill at pill_width * 2 with the real pill height (:1271, bipmove_fix_pill), and the first result whose pill is free (collision_test_pill) wins.
 * The port ran the inner repair at the position alone (reach 0.4 wu) and took its answer unchecked; the loop reaches 0.8. Nothing within reach is free: OpenCE returns FALSE there and its
 * callers try another anchor (players.c:2096-2122) or give up, the port has no other anchor, so amove_total_repair_failed counts it and the body gets the first fix_pill answer (the old
 * behaviour); a start deeper inside a hull than 0.8 wu is illegal in OpenCE too. A free pill is left where it is. The gate: the features' deepest overlap over PILL_REPAIR_DEPTH or a centre
 * in solid. DEPARTURE: a spot is accepted when its overlap is under PILL_ACCEPT_DEPTH, not zero as collision_test_pill: OpenCE repairs teleports, never a scenario start (player_spawn), and
 * the authored a30 start overlaps the lifepod's slab by 3 cm; the mover's own depenetration handles a shallow overlap (docs/PERF_NOTES.md "K2-C4"). origin = the object origin, moved in place. */
#define PILL_REPAIR_DEPTH 0.003f
#define PILL_ACCEPT_DEPTH 0.1f
static const float fudge_vectors[18][3] = {   /* bipeds.c:555, the first 18 of 27 */
    { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.70710677f, 0.0f, 0.70710677f }, { 0.57735026f, 0.57735026f, 0.57735026f }, { 0.57735026f, -0.57735026f, 0.57735026f },
    { 0.70710677f, 0.70710677f, 0.0f }, { 0.70710677f, -0.70710677f, 0.0f }, { 0.0f, 0.70710677f, 0.70710677f }, { 0.0f, -0.70710677f, 0.70710677f }, { -1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f },
    { 0.0f, -1.0f, 0.0f }, { -0.70710677f, -0.70710677f, 0.0f }, { -0.70710677f, 0.70710677f, 0.0f }, { -0.70710677f, 0.0f, 0.70710677f }, { -0.57735026f, -0.57735026f, 0.57735026f },
    { -0.57735026f, 0.57735026f, 0.57735026f } };
/* The gate (does the placement need a repair at all) uses OpenCE's own free test with the port's 3 mm tolerance; the acceptance of a repaired spot uses PILL_ACCEPT_DEPTH (see above). */
static int pill_overlaps(const float base[3], float height, float r, float tolerance) {
    bipmove_hit_t deepest;
    return (bipmove_test_point(M.bsp, base, height, r, 0.0f, &deepest) && deepest.t > tolerance) || solid_at(base);
}
static void pill_repair(const bipmove_kind_t *k, float crouch, float origin[3]) {
    float r = k->collision_radius, base[3] = { origin[0], origin[1], origin[2] + r }, height = amove_player_height(crouch), fixed[3], first[3] = { 0.0f, 0.0f, 0.0f };
    int have_first = 0;
    if (!pill_overlaps(base, height, r, PILL_REPAIR_DEPTH)) return;
    for (int i = 0; i < 18; i++) {
        float at[3] = { shz_fmaf(2.0f * r, fudge_vectors[i][0], base[0]), shz_fmaf(2.0f * r, fudge_vectors[i][1], base[1]), shz_fmaf(2.0f * r, fudge_vectors[i][2], base[2]) };
        if (bipmove_point_solid(M.bsp, at)) continue;   /* cluster_index == NONE: outside the world */
        if (!bipmove_fix_pill(M.bsp, at, 2.0f * r, height, r, fixed)) continue;
        if (!pill_overlaps(fixed, height, r, PILL_ACCEPT_DEPTH)) {
            origin[0] = fixed[0]; origin[1] = fixed[1]; origin[2] = fixed[2] - r;
            return;
        }
        if (!have_first) { dce_memcpy(first, fixed, sizeof first); have_first = 1; }
    }
    amove_total_repair_failed++;
    if (have_first) { origin[0] = first[0]; origin[1] = first[1]; origin[2] = first[2] - r; }   /* the port's earlier answer: the first fix_pill result, valid or not */
}

/* biped_update_moving for the player, reduced to its physics call (bipeds.c:3765-3854 builds movement_desired from the control and the player information; here the caller's
 * velocity model builds it). One call stands for `dt` seconds: bipmove works in ticks (a velocity is wu per call), so the call is fed `dt` worth of displacement and the
 * vertical speed is converted wu/s <-> wu per call around it; the gravity the mover subtracts (BIPMOVE_GRAVITY per call) is replaced by the port's g * dt^2 by pre-adding the
 * difference. At dt = 1/30 s and g = BIPMOVE_GRAVITY * 900 that is no correction at all. */
static float player_crouch_lift;   /* amove_player_crouch_lift: the next step's physics.crouch_velocity (bipeds.c:3945-3953) */
static float player_last_dt;       /* #50: the seconds of the last exact step (the ground's vertical velocity, wu per call, is rescaled when the call length changes) */
void amove_player_crouch_lift(float lift) { player_crouch_lift = finite_step(lift, 0.0f) ? lift : 0.0f; }

#if DCE_MULTIPLAYER
static int player_step_body(body_t *b, uint32_t id, uint8_t kind, const amove_player_in_t *in, const float aiming[3], float feet[3], amove_player_out_t *out) {
#else
int amove_player_step_aim(const amove_player_in_t *in, const float aiming[3], float feet[3], amove_player_out_t *out) {
#endif
    dce_memset(out, 0, sizeof *out);
    const float lift_in = player_crouch_lift;   /* one call only */
    player_crouch_lift = 0.0f;
    out->fall_speed = in->fall_speed;
    if (!M.on) return -1;
    const float fall_in = finite_step(in->fall_speed, 0.0f) ? in->fall_speed : 0.0f;   /* a NaN speed is no speed (the caller's own state is untouched: out->fall_speed is rewritten below) */
#if !DCE_MULTIPLAYER
    body_t *b = &bodies[AMOVE_PLAYER_BODY];
#endif
    const bipmove_kind_t *k = &M.player;
    float dt = in->dt;
    dt = shz_clampf(dt, 1.0e-4f, 0.1f);
    float vdt = shz_fmaxf(dt, 1.0f / 60.0f);   /* the divisor of the speed read back: one call's ground press (1/128 wu) is not a speed at a very short dt */
    float origin[3] = { feet[0], feet[1], feet[2] - k->collision_radius };
    /* A teleport (spawn, checkpoint, vehicle exit) restarts biped_new's state. The caller keeps the CAMERA and rebuilds the feet from it every frame (cam - eye offset), and the eye offset
     * follows the crouch blend: the rebuilt feet may differ from what the mover wrote by float rounding, so the player compares with a millimetre (a walking body never moves that
     * far between two calls unseen), the actors (whose position is stored as it was written) with 1e-5. */
    if (!b->valid
#if DCE_MULTIPLAYER
        || b->id != id || b->kind_gp != kind
#endif
        || shz_fabsf(b->last[0] - origin[0]) > 1.0e-3f || shz_fabsf(b->last[1] - origin[1]) > 1.0e-3f || shz_fabsf(b->last[2] - origin[2]) > 1.0e-3f) {
        start_state(b, k, origin);
        pill_repair(k, in->crouch, origin);
#if DCE_MULTIPLAYER
        b->id = id; b->variant = GP_INVALID_ID; b->kind_gp = kind; b->valid = 1;
#else
        b->id = 0; b->variant = GP_INVALID_ID; b->kind_gp = 0; b->valid = 1;
#endif
        frame.resets++; amove_total_resets++;
    }
    out->start[0] = origin[0]; out->start[1] = origin[1]; out->start[2] = origin[2] + k->collision_radius;
    b->st.airborne = in->airborne != 0;   /* the caller owns the flag (it read it from the last step, or a jump / a fresh level sets it) */
    int was_airborne = b->st.airborne;
    if (!was_airborne || origin[2] < b->air_low) b->air_low = origin[2];
    if (was_airborne)   /* the vertical speed in wu per call, with the gravity of this dt: the mover subtracts BIPMOVE_GRAVITY, so add what that is too much */
        b->st.velocity[2] = -fall_in * dt + (BIPMOVE_G - AMOVE_PLAYER_GRAVITY * bipmove_gravity_scale() * dt * dt);   /* both scaled by the arena's gravity (bipmove.h) */
    else if (in->exact && player_last_dt > 0.0f)
        b->st.velocity[2] *= shz_divf(dt, player_last_dt);   /* the ground velocity along the slope, wu per call of this length */
    if (in->exact) {   /* #50 bipeds.c :3562: the step starts from the body's own velocity (the last step's clipped one, level.c walk_vel), wu per call */
        b->st.velocity[0] = finite_step(in->velocity[0], in->velocity[1]) ? in->velocity[0] * dt : 0.0f;
        b->st.velocity[1] = finite_step(in->velocity[0], in->velocity[1]) ? in->velocity[1] * dt : 0.0f;
        player_last_dt = dt;
    }
    bipmove_input_t mi;
    bipmove_input_default(&mi);
    float hx = in->heading[0], hy = in->heading[1];
    if (!(shz_vec2_magnitude_sqr(shz_vec2_init(hx, hy)) > 1.0e-8f)) { hx = 1.0f; hy = 0.0f; }
    mi.forward[0] = hx;
    mi.forward[1] = hy;
    /* OpenCE's biped_update_moving gets physics.aiming from unit_get_aiming_vector (:3560), not from object.forward.
     * A normal biped is held by a climbable surface and its vertical-wall branch (:2503) projects this full vector
     * onto that wall.  Keeping only heading here made the Chief's look-up ladder tutorial a horizontal push. */
    float ax = aiming ? aiming[0] : hx, ay = aiming ? aiming[1] : hy, az = aiming ? aiming[2] : 0.0f;
    if (!(shz_vec3_magnitude_sqr(shz_vec3_init(ax, ay, az)) > 1.0e-8f)) { ax = hx; ay = hy; az = 0.0f; }   /* host callers predating aiming keep their yaw-only behaviour */
    mi.aiming[0] = ax;
    mi.aiming[1] = ay;
    mi.aiming[2] = az;
    /* #50 exact: OpenCE's limits (bipeds.c :3840 run_acceleration / 30, :3848-3849 airborne_acceleration / 30 a tick; a call of dt seconds changes the velocity, wu per call, by a * dt^2).
     * Otherwise the port's old instant velocity on the ground and in the air (host callers that predate the fields). */
    mi.acceleration_maximum = in->exact ? in->accel * dt * dt : BIPMOVE_REAL_MAX;
    mi.airborne_acceleration_maximum = in->exact ? in->air_accel * dt * dt : BIPMOVE_REAL_MAX;
    mi.player = 1;
    mi.crouch = in->crouch;
    if (was_airborne) {   /* bipeds.c:3945-3953: the air only; the pill top lowers by the same amount (biped_get_physics_pill), so the feet rise and the head stays. bipmove.c:1723 adds it before the pill move, :1895 takes it off the velocity */
        const float full = k->height_standing - k->height_crouching;   /* one whole blend, from the tag */
        mi.crouch_velocity = lift_in > full ? full : (lift_in < -full ? -full : lift_in);
    }
    /* The instant air control has one hole OpenCE's 0.035 / 30 air acceleration does not: the desired velocity replaces the horizontal velocity every airborne frame, so a face steeper
     * than the walkable limit clips it along the slope each frame and the clipped vertical part is kept (v * tan(slope), the body climbs the wall: b30b feet (-13.8, -16.6, -79.141)
     * heading 0 rose 5.8 wu in 53 frames). While airborne the part of the desired horizontal step that pushes into such a face is therefore dropped (the step is redone from the same state
     * with it removed: the wall is the hit normal's horizontal direction; nothing in OpenCE does this, the wall just takes the velocity OpenCE's slow air control would have kept). Only a
     * face that faces up (n.z > 0) can lift a clipped velocity; a ceiling or an overhang keeps the full air control.
     * Halo: DCE DEPARTURE (OpenCE units/bipeds.c biped_update_airborne :2113 / :2447 limits the air velocity change to airborne_acceleration_maximum per tick, the port's instant control is
     * the departure and this redo its patch): the redo only counts once the body has risen AMOVE_WALL_BUDGET above the lowest point of its airborne stretch. Below that the step is OpenCE's
     * own mover step. The unconditional redo trapped a body in a prop crease for good (a10d oxy tank pile: the strip took every way out of a V between two faces just under walkable, and
     * the body stayed airborne), while the b30b wall (-13.8, -16.6, -79.141) still cannot be climbed (rise 0.04 wu, was 5.2 without the redo). tests/amove_wedge_test.c pins both. */
    float want[2] = { finite_step(in->delta[0], in->delta[1]) ? in->delta[0] : 0.0f, finite_step(in->delta[0], in->delta[1]) ? in->delta[1] : 0.0f };
    const bipmove_actor_t st0 = b->st;
    const float origin0[3] = { origin[0], origin[1], origin[2] };
    bipmove_physics_t step;
    for (int pass = 0;; pass++) {
        shz_vec2_t md = shz_vec2_dot2(shz_vec2_init(want[0], want[1]), shz_vec2_init(hx, hy), shz_vec2_init(-hy, hx));
        mi.movement_desired[0] = md.x;
        mi.movement_desired[1] = md.y;
        bipmove_actor_step(M.bsp, &b->st, k, &mi, origin, &step);
        if (in->exact || !was_airborne || pass >= AMOVE_WALL_REDOS || !(origin[2] > b->air_low + AMOVE_WALL_BUDGET)) break;   /* the budget: below it the step is OpenCE's own; exact: OpenCE's slow air control, no redo (#50) */
        int pushed = 0;
        for (int i = 0; i < step.hit_count; i++) {
            const float *n = step.hits[i].plane.n;
            shz_vec2_t nxy = shz_vec2_init(n[0], n[1]);
            float nn = shz_vec2_magnitude_sqr(nxy), into = shz_vec2_dot(shz_vec2_init(want[0], want[1]), nxy);
            if (!(n[2] > 0.0f && n[2] < k->minimum_normal_k && nn > 1.0e-6f && into < -1.0e-6f)) continue;
            float scale = shz_divf(into, nn);   /* the horizontal part along the face's own xy direction: what is left slides along its contour line and cannot be lifted */
            want[0] = shz_fmaf(-scale, n[0], want[0]); want[1] = shz_fmaf(-scale, n[1], want[1]);
            pushed = 1;
        }
        if (!pushed) break;
        b->st = st0;
        dce_memcpy(origin, origin0, sizeof origin);
        frame.wall_redos++;
    }
    if (!finite_f32(origin[0]) || !finite_f32(origin[1]) || !finite_f32(origin[2])) {
        dce_memcpy(origin, origin0, sizeof origin);
        b->st.velocity[0] = 0.0f;
        b->st.velocity[1] = 0.0f;
        b->st.velocity[2] = 0.0f;
    }
    for (int a = 0; a < 3; a++) {
        if (!finite_f32(b->st.velocity[a]))
            b->st.velocity[a] = 0.0f;
    }
    feet[0] = origin[0]; feet[1] = origin[1]; feet[2] = origin[2] + k->collision_radius;
    dce_memcpy(b->last, origin, sizeof origin);
    b->stamp = 0;
    out->grounded = !b->st.airborne;
    out->landed = was_airborne && out->grounded;
    out->fall_speed = out->grounded ? 0.0f : shz_divf(-b->st.velocity[2], vdt);
    if (out->landed) out->impact = shz_divf(step.landing_velocity, vdt);
    out->blocked = blocked_by_wall(&step, k);
    out->velocity[0] = shz_divf(b->st.velocity[0], dt);   /* bipeds.c :3033: the clipped velocity, wu/s */
    out->velocity[1] = shz_divf(b->st.velocity[1], dt);
    frame.moves++; frame.player_steps++; amove_total_moves++;
    return 0;
}

#if DCE_MULTIPLAYER
int amove_player_step_aim(const amove_player_in_t *in, const float aiming[3], float feet[3], amove_player_out_t *out) {
    return player_step_body(&bodies[AMOVE_PLAYER_BODY], 0, 0, in, aiming, feet, out);
}
int amove_human_step(unsigned body, uint32_t id, const amove_player_in_t *in, const float aiming[3], float feet[3], amove_player_out_t *out) {
    if (!M.on || body >= GP_MAX_ACTORS || id == GP_INVALID_ID) {
        dce_memset(out, 0, sizeof *out);
        out->fall_speed = in->fall_speed;
        return -1;
    }
    body_t *b = &bodies[body];
    /* A new occupant/respawn starts like a fresh player body, including the
     * airborne wall budget and flying-NPC flag left by a previous occupant. */
    if (!b->valid || b->id != id || b->kind_gp != AMOVE_HUMAN_KIND) dce_memset(b, 0, sizeof *b);
    return player_step_body(b, id, AMOVE_HUMAN_KIND, in, aiming, feet, out);
}
#endif

int amove_player_step(const amove_player_in_t *in, float feet[3], amove_player_out_t *out) {
    const float yaw_aim[3] = { in->heading[0], in->heading[1], 0.0f };
    return amove_player_step_aim(in, yaw_aim, feet, out);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void amove_set_fall_limit(float wu_per_tick) { fall_limit = wu_per_tick; }
#endif
int amove_fell(unsigned body) {
    if (body >= AMOVE_BODIES || !bodies[body].fell) return 0;
    bodies[body].fell = 0;
    return 1;
}

float amove_radius(const amove_body_t *who) { return M.on ? kind_of(who->variant_tag, who->kind)->collision_radius : 0.2f; }
float amove_origin_lift(const amove_body_t *who) {
    int how;
    if (!M.on) return 0.2f;
    const bipmove_kind_t *k = pick_kind(who->variant_tag, who->kind, &how);
    return (k->biped_flags & BIPMOVE_KIND_PILL_CENTERED) ? 0.0f : k->collision_radius;   /* bipeds.c:665 biped_get_physics_pill: the base is the origin + radius unless the biped is pill centred at the origin */
}

void amove_moved(unsigned body, const float pos[3]) {
    if (body < AMOVE_BODIES && bodies[body].valid) dce_memcpy(bodies[body].last, pos, 12);
}

int amove_settle(uint32_t now, int (*slot_of)(void *user, unsigned body, amove_slot_t *out), void *user) {
    if (!M.on) return 0;
    int stepped = 0;
    for (unsigned i = 0; i < AMOVE_BODIES; i++) {
        body_t *b = &bodies[i];
        amove_slot_t s;
#if DCE_MULTIPLAYER
        if (b->valid && b->kind_gp == AMOVE_HUMAN_KIND) continue;   /* already stepped by the human tick */
#endif
        if (!b->valid || !b->st.airborne || b->flying) continue;   /* a flying biped is always airborne: it has no fall to settle, and stepping it every idle tick would cost the mover time an idle actor must not */
        int32_t late = (int32_t)(now - b->stamp);   /* ticks since the body last moved: one gravity tick each (a frame can span several), at most AMOVE_SETTLE_MAX */
        if (late <= 0 || !slot_of(user, i, &s) || differs(b->last, s.pos)) continue;
        if (late > AMOVE_SETTLE_MAX) late = AMOVE_SETTLE_MAX;
        const float none[3] = { 0.0f, 0.0f, 0.0f };
        for (int t = 0; t < late && b->st.airborne; t++) {
            amove_step(i, &s.who, b->stamp + 1, s.pos, none);
            frame.settles++;
            stepped++;
        }
        b->stamp = now;
    }
    return stepped;
}

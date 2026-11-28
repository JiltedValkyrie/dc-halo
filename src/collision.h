/* Collision against the a10 collision BSP (solid-leaf tree: tools/assets/convert_collision.py, bsp/<name>.dcc). */
#ifndef COLLISION_H
#define COLLISION_H
#include <stddef.h>
#include <stdint.h>

#define COLL_MATERIAL_NONE 255   /* tools/assets/convert_collision.py MATERIAL_NONE; the footstep tables have no entry for it */

typedef struct {
    float fraction;      /* 0..1 along the move where it stops */
    float normal[3];     /* plane normal at the hit, facing the mover */
    float push[2];       /* horizontal unit direction that frees a body flank caught on a face (0 0 when none) */
    uint8_t material;    /* material type of the surface hit (OpenCE global material type 0..31), COLL_MATERIAL_NONE when unknown: a
                          * DCCB v2/v3 file, a coll model, placed scenery (objcoll) or a miss. Set by coll_trace and its callers */
} coll_trace_t;

int coll_load(const char *path);                 /* 0 ok */
void coll_free(void);
int coll_loaded(void);   /* a BSP is loaded, or coll_set_analytic is on */
/* FIREFIGHT's arena has no BSP: 1 makes coll_loaded true with nothing but the coll_set_extra hook as the world (every trace is the hook's). 0 undoes it (the BSP unload). */
void coll_set_analytic(int on);
/* Per-frame cost counters (PERF_PLAN phase 0): BSP point descents, sheets that got a bounds test, sheets that reached the face test. */
typedef struct { uint32_t point_traces, sheet_boxtests, sheet_facetests; } coll_stats_t;
void coll_stats_read_reset(coll_stats_t *out);
/* SERIAL_VERBOSE images only (F-FRAMETIME-CATCHUP phase 2, level.c ft_obs): the counters without the reset, and an observer coll_trace calls at its start (phase 0), after the BSP
 * (1) and at its end (2, arg 1 when the extra hook's hit was the nearer); coll_trace_vision calls 0 and 1. NULL clears it. */
void coll_stats_peek(coll_stats_t *out);
typedef void (*coll_observer_fn)(unsigned phase, int arg);
void coll_set_observer(coll_observer_fn fn);
void coll_debug_sheet_grid(int enable);   /* tests only: 0 forces the linear sheet scan (the grid is a conservative speed-up with the same hits) */
int coll_point_leaf(const float p[3]);            /* BSP leaf index, -1 for solid/unavailable */
/* The loaded level's bsp3d tables (nodes {plane, back, front}, planes {a, b, c, d}), for src/bipmove.c: the OpenCE biped mover descends the same tree, so the .dcc is read
 * once. The pointers stay valid until coll_free / the next coll_load (the 4 byte aligned blobs of coll_load's buffer). Returns 0 ok, -1 when no level is loaded. */
int coll_tables(const uint32_t **nodes, uint32_t *node_count, const float **planes, uint32_t *plane_count);

/* Sweep a sphere of `radius` from a to b against the level BSP and the extra hook. Returns 1 when something was hit before b. */
int coll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t);
/* F-AI-COLL-RAY: campaign/Firefight AI-only fast FIPR BSP segment descent (shz_dce_bsp_descend_segment).
 * Gated by caller under DEBUG > AI > AI FAST COLL (default OFF); player and MP never call this and keep coll_trace byte-identical. */
int coll_trace_fast_ai(const float a[3], const float b[3], float radius, coll_trace_t *t);
/* The level BSP alone (the tree and its two-sided sheets), no extra hook: a blast's scorch ray (OpenCE decals.c:2305-2313 _structure | _media, no object bit). */
int coll_trace_structure(const float a[3], const float b[3], float radius, coll_trace_t *t);
/* #383: a flying actor's way from a to b (OpenCE ai/path.c:695 path_3d_available): one BSP ray; 1 open, else how far it got (0..1). */
float coll_path_3d(const float a[3], const float b[3]);
/* A sight ray: the level BSP's solid hull only, no two-sided sheets and no extra hook (placed scenery). Returns 1 when it hits. */
int coll_trace_vision(const float a[3], const float b[3], coll_trace_t *t);
/* Extra world geometry swept by every coll_trace after the BSP (objcoll_trace: placed scenery). Fill t (fraction 1 on a miss),
 * return 1 on a hit; the nearer of BSP and hook wins. Not called from inside itself or from coll_model_trace. NULL clears it. */
typedef int (*coll_extra_fn)(const float a[3], const float b[3], float radius, coll_trace_t *t);
void coll_set_extra(coll_extra_fn fn);

/* One OpenCE collision model baked by tools/assets/convert_door_collision.py (a machine's coll node, DCCB v3), swept like the level. */
typedef struct { const void *nodes, *planes, *sheets; uint32_t sheet_count; } coll_model_t;
int coll_model_parse(const void *data, size_t size, coll_model_t *m);   /* 0 ok; data 16 byte aligned, stays owned by the caller */
int coll_model_trace(const coll_model_t *m, const float a[3], const float b[3], float radius, coll_trace_t *t);

/* Player body: two spheres, feet at pos and head COLL_HEAD above it. Returns the nearest hit of the two. */
#define COLL_RADIUS 0.2f
#define COLL_HEAD 0.30f   /* OpenCE cyborg: standing collision height 0.70 = 0.2 + 0.30 + 0.2 */
#define COLL_CROUCH_HEAD 0.10f
#define COLL_STEP 0.12f   /* the FALLBACK mover's snap-down under a resting body (level.c gravity trace); NOT a step-up height: coll_slide_height has no step-up any more */
/* OpenCE a10 cyborg: camera height over the floor, standing / crouching; crouch_transition_time. Pill height blends with crouch too. */
#define COLL_EYE_STAND 0.62f
#define COLL_EYE_CROUCH 0.35f
#define COLL_CROUCH_TIME 0.2f
float coll_eye_over_body_centre(float head);   /* F109: how far the eye is above the body's bounding sphere centre (half the pill: COLL_RADIUS + head / 2 over the floor), crouch aware */
float coll_eye_offset(float head);   /* eye height above the feet sphere centre for a head sphere height (crouch = how far head is below COLL_HEAD) */
int coll_trace_body(const float a[3], const float b[3], coll_trace_t *t);
/* head is the upper sphere's height above the feet-sphere centre. */
int coll_trace_body_height(const float a[3], const float b[3], float head, coll_trace_t *t);

/* Move pos by delta, sliding along walls. No step-up (OpenCE has none: bipmove.c climbs lips with edge cylinders); the FALLBACK mover when the .dcm did not load. Returns 1 if it ended blocked by a wall. */
int coll_slide(float pos[3], const float delta[3]);
int coll_slide_height(float pos[3], const float delta[3], float head);
/* The sliding rule of coll_slide: clip `vel` against the `np` plane normals touched (1.001 overbounce each; the crease of the first two when it still pushes into one). */
void coll_clip_to_planes(float vel[3], float pn[][3], int np);

/* Drop by up to `max_drop`. Returns 1 and moves pos onto the floor when one is found, else 0. */
int coll_ground(float pos[3], float max_drop);

#endif

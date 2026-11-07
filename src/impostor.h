/* Impostor cards: offline-baked views of an object model (tools/assets/bake_impostors.py, impostors.pak) drawn as one
 * camera-facing quad in place of the mesh. Dreamcast adaptation, not Halo behaviour: OpenCE draws every visible object as a
 * mesh, down to detail_cutoff_pixels[0] (docs/archive/graphics/IMPOSTORS.md). Cards let objects the port used to cut at MODEL_FAR, or drop
 * when the vertex list ran out, be drawn again for 4 vertices each; the nearest objects keep their meshes.
 * Parsing, view choice, card geometry and the mesh/card decision only: no KOS/PVR calls (upload and drawing live in level.c). */
#ifndef IMPOSTOR_H
#define IMPOSTOR_H

#include <stdint.h>

#define IMPOSTOR_HEADER 48
#define IMPOSTOR_CEL_BYTES 36
#define IMPOSTOR_MAX_CELS 64

typedef struct {
    uint16_t cels, side, grid;
    uint8_t fmt, flags, mips;
    float half;          /* card half size, world units at placement scale 1 */
    float radius;        /* model radius about its origin (as level.c model_t.radius) */
    float cutoff0;       /* OpenCE detail_cutoff_pixels[0]: no drawing below this projected diameter */
    float centre[3];     /* card centre, model space */
    uint32_t tex_offset, tex_size;
    float cel[IMPOSTOR_MAX_CELS][9];   /* toward-camera direction, image right, image up (model space, unit) */
} impostor_t;

/* Header and view table of an impostors.pak blob; `size` = bytes available from its start (the texture may be absent).
 * 0 ok, -1 malformed. */
int impostor_parse(impostor_t *im, const void *blob, uint32_t size);

/* DCIA scripted atlas. Pointers borrow the resident metadata blob, not texture memory. */
typedef struct {
    impostor_t atlas;
    uint16_t frames, poses;
    uint32_t graph_crc, model_crc, texture_offset;
    const uint8_t *roots, *samples;
} impostor_motion_t;
typedef struct {
    float rotation[4], translation[3], centre[3], half;
    unsigned first_cell;
    /* The two poses either side of the frame and their weights (1 - t, t), for a card that cross-fades (Cortana's additive card: the two
     * pictures add to one at every frame). The fields above stay the nearest pose, which every other card draws. */
    unsigned pair_cell[2];
    float pair_half[2], pair_centre[2][3], pair_weight[2];
} impostor_sample_t;
int impostor_motion_parse(impostor_motion_t *motion, const void *blob, uint32_t size);
void impostor_motion_sample(const impostor_motion_t *motion, float frame, impostor_sample_t *out);
uint32_t impostor_crc32(const void *data, uint32_t size);

/* The baked view nearest to the camera: `to_camera` = camera - object, model space, any length. */
unsigned impostor_pick(const impostor_t *im, const float to_camera[3]);

/* Texture rectangle of a view: u0 v0 u1 v1 (v down). */
void impostor_uv(const impostor_t *im, unsigned cel, float uv[4]);

/* Card corners in view space (x right, y up, z depth), order top-left, top-right, bottom-left, bottom-right (one strip).
 * centre: card centre in view space; up/right: the view's image axes in view space; half: half size in world units.
 * The card faces the screen, rolled so the view's up stays up on screen (straight above or below, its right decides).
 * It is pulled `bias` world units toward the eye along the view ray and shrunk to keep its size on screen, so a card
 * standing in a wall or the floor is not cut in half. 0: nothing to draw (the card does not clear near_z). */
int impostor_card(const float centre[3], const float up[3], const float right[3], float half, float bias, float near_z,
                  float out[4][3]);

/* Mesh or card for one object, decided nearest first (level.c draw_models). */
enum { IMPOSTOR_DRAW_NEAR, IMPOSTOR_DRAW_FAR, IMPOSTOR_DRAW_CARD, IMPOSTOR_DRAW_NONE };
typedef struct {
    int has_card;        /* an impostor with a resident texture */
    int force_card;      /* card required (cutscene REPRESENTATION card, .pl byte 29 card); missing card never selects a mesh */
    int force_mesh;      /* mesh required (.pl byte 29 mesh / cutscene mesh actor): no card rule applies. force_card wins when both */
    int locked;          /* never a card and never far: space-scale geometry, a hero in a cinematic */
    int animated;        /* a posed biped near enough to animate: its card would freeze it */
    int beyond_mesh;     /* past the port's mesh range (MODEL_FAR) */
    int list_full;       /* the vertex list has no room for another mesh */
    int pressure;        /* level.c LOD pressure */
    int hero;            /* HERO_MODELS: keeps its near version under pressure */
    float radius_px;     /* bounding radius on screen, pixels */
    float distance_sq;   /* camera to placement, world units squared */
    uint32_t spent;      /* list vertices the objects drawn so far used */
    uint32_t budget;     /* the objects' share of the list (OBJECT_VERTEX_BUDGET) */
    /* VIDEO MORE object detail (impostor_detail_levels); 0 = the High default below */
    float lod_pixels;    /* below this projected radius the far mesh */
    float card_pixels;   /* below this projected radius a card replaces a static mesh */
    float card_distance; /* beyond this world distance a card replaces any non-forced mesh */
    int actor;           /* a placement bound to an actor (biped) */
    int all_cards;       /* Performance: every actor with a card is a card at any range */
    int always_far;      /* Performance: the lowest LOD always, never the near mesh */
    int shooter;         /* a live actor firing at the player: never culled for range, whatever the quality (card, else far mesh) */
    int keep_far;        /* live enemy or budget-protected cutscene character: preserve lowest mesh; beyond_mesh forces it past preset range */
    int floor_near;      /* a non-hero character inside its near floor (level.c draw_models, model_tier.h model_tier_far: the projected diameter at or
                          * above its own OpenCE super-low cutoff): the near mesh; no card or far mesh from the port's own rules (Performance all_cards
                          * and always_far, the size / distance / budget cards, LOD pressure, the budget half). A forced card, the mesh range
                          * (beyond_mesh) and a full list still decide. OpenCE models.c:1059-1063 draws super low only below that cutoff. */
} impostor_choice_t;
#define IMPOSTOR_PIXELS 3.0f      /* Dreamcast: below this projected radius a card replaces a static mesh */
#define IMPOSTOR_LOD_PIXELS 48.0f /* below this the far mesh (level.c MODEL_LOD_PIXELS, Halo's detail_cutoff_pixels idea) */
#define IMPOSTOR_DISTANCE 15.0f /* beyond this world distance, cards also replace posed non-heroes */
int impostor_choose(const impostor_choice_t *c);
/* 1 when the camera is inside a placed model's bounding box (model space lo..hi; world = rows r * local * scale + pos). Dreamcast departure
 * (docs/archive/feature/VEHICLES.md "a30 start inside pod_of_death"): the camera stands inside a hollow model, so its near geometry is drawn whatever the
 * far scenery / quality rules say; OpenCE has no such rule (it picks the LOD by projected pixels, and a camera inside is the highest). */
int impostor_camera_inside(const float r[9], const float pos[3], float scale, const float lo[3], const float hi[3], const float cam[3]);
/* VIDEO MORE object detail, a Dreamcast fill/vertex option (OpenCE has none): 0 performance (actor cards, lowest LOD), 1 balanced, 2 fidelity (near mesh always while the budget allows),
 * 3 xtreme (fidelity's rules; the Chief's super high geometry, src/model_tier.h).
 * env_level: the Chief's reflection mesh level of that preset (src/env_levels.h ENV_LEVEL_*; docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Preset mapping"): 1 the visor on its base mesh,
 * 2 the visor tessellated 4x, 3 tessellated 16x plus the armor reflection. Gameplay only, like the rest: a cutscene uses the full level. */
typedef struct { float lod_pixels, card_pixels, card_distance; int all_cards, always_far; int env_level; } impostor_detail_t;
#define IMPOSTOR_DETAIL_LEVELS 4
extern const impostor_detail_t impostor_detail_levels[IMPOSTOR_DETAIL_LEVELS];

/* Card residency policy of one model, a pure seam over level.c so it is host-testable. OpenCE draws every object as a mesh
 * (render_objects.c render_object_list), so a card is a Dreamcast adaptation and a card request that cannot be satisfied
 * degrades to the mesh, the OpenCE behaviour, instead of failing the scene or hiding the object. Vehicles follow the same
 * rule as every other model (Default is the mesh, as in Halo-64). A model with card and mesh instances is a mixed model
 * whose mesh textures stay resident. The scene is never aborted for a card. */
enum { IMPOSTOR_ATLAS_UNTRIED, IMPOSTOR_ATLAS_RESIDENT, IMPOSTOR_ATLAS_NO_PAK, IMPOSTOR_ATLAS_NO_ROW,
       IMPOSTOR_ATLAS_BAD, IMPOSTOR_ATLAS_VRAM };
typedef struct {
    int card_requested;        /* some actor/placement of the model asks for a card (REPRESENTATION 2, .pl byte 29 == 2) */
    int mesh_requested;        /* some other actor/placement of the same model still draws its mesh */
    int atlas;                 /* IMPOSTOR_ATLAS_*: the static atlas of impostors.pak */
    unsigned clips_needed;     /* cutscene graph clips of the model (0 in gameplay or without a graph) */
    unsigned clips_resident;   /* of them with a resident scripted atlas */
} impostor_card_state_t;
enum { IMPOSTOR_CARD_NONE,     /* nothing asks for a card */
       IMPOSTOR_CARD_OK,       /* atlas (and every clip) resident: card actors draw cards */
       IMPOSTOR_CARD_DEGRADE }; /* request unsatisfied: the model's placements draw as meshes */
int impostor_card_resident(const impostor_card_state_t *s);
int impostor_card_verdict(const impostor_card_state_t *s);
/* Mesh textures may stay unloaded: card resident and no other instance needs the mesh. Mixed card + mesh instances of one
 * model keep its mesh textures. */
int impostor_card_mesh_skippable(const impostor_card_state_t *s);
/* Short reason a card is not resident (for the loading log). */
const char *impostor_card_reason(const impostor_card_state_t *s);
/* A placement's representation (0 default, 1 mesh, 2 card) after the model's verdict: a degraded model's card requests
 * become 0 (default policy, mesh); everything else is unchanged. */
unsigned impostor_card_representation(unsigned representation, int verdict);

#endif

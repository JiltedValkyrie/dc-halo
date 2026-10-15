/* Impostor cards: offline-baked views of an object model (tools/assets/bake_impostors.py, impostors.pak) drawn as one
 * camera-facing quad in place of the mesh. Dreamcast adaptation, not Halo behaviour: OpenCE draws every visible object as a
 * mesh, down to detail_cutoff_pixels[0] (docs/IMPOSTORS.md). Cards let objects the port used to cut at MODEL_FAR, or drop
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
    int force_card;      /* cutscene card required; missing card never selects a mesh */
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
} impostor_choice_t;
#define IMPOSTOR_PIXELS 28.0f     /* below this screen radius a card replaces the mesh (64 px cell = 32 px radius at 1:1) */
#define IMPOSTOR_LOD_PIXELS 48.0f /* below this the far mesh (level.c MODEL_LOD_PIXELS, Halo's detail_cutoff_pixels idea) */
#define IMPOSTOR_DISTANCE 15.0f /* beyond this world distance, cards also replace posed non-heroes */
int impostor_choose(const impostor_choice_t *c);

#endif

/* Mesh shadow volumes (OBJECT SHADOWS "WORLD SERIES (LOW)" / "(HIGH)"): a hero's own posed low-detail mesh turned into PVR modifier volumes the way John Brooks'
 * World Series Baseball 2K2 renderer builds its character shadows. Portable C (no KOS), host tested by tests/shadow_mesh_test.c. level.c collects the mesh
 * (ws_capture) and sends the volumes (ws_send); docs/CAMPAIGN_PRESENTATION.md "World Series shadows" has the trace and the boot checks.
 *
 * DERIVED from John Brooks' code (third_party/JBrooksBSI/WorldSeries2K2/Render.c, Copyright (c) 2000 Blue Shift, Inc.; used with permission by John Brooks,
 * see third_party/JBrooksBSI/NOTICE.md): the technique of Ren_ShadowNonMorph / Ren_ShadowStrips (Render.c:1066-1170, 379-990) re-written for this engine:
 *   - EVERY triangle of the posed mesh is a shadow caster, lit or not, no facing test (KMY_CULLING_NONE): its surface and a side from each of its edges to ONE
 *     apex far down the screen (fShadowY = 100000240, x of the strip's first vertex), so each triangle sweeps a column down the screen;
 *   - the volume's depth is the triangle's own, pushed back by (500 - 1) / 500 in 1/w (fShadowZScale), and the apex takes the depth of the object's reference
 *     vertex: the column only shades what lies at the body's depth (the field under the feet, the body below an arm), nothing far behind, with no floor ray;
 *   - one volume per strip (KMY_OBJ_NORMAL_MODIFIER ... KMY_VOLUME_INSIDE_LAST): here one volume per skeleton node, the node's triangles, whose shared inner
 *     sides cancel in the PVR's crossing count and are therefore not sent (only the node's boundary edges get a side: fewer triangles, the same volume).
 * Port adaptations (each a Dreamcast / engine constraint, not a change of the look):
 *   - our meshes are indexed triangle lists, not his byte strips: the weld by bind position finds a node's boundary edges (a texture seam is not one);
 *   - his column runs straight down the screen (a baseball broadcast camera under a high sun); Halo's cutscene cameras roll and look down, so the column runs
 *     along the room's light (OpenCE objlight shadow_dir) as projected on the screen at the hero, straight down when that projection is degenerate;
 *   - his volumes are per vertex intensity polygons in two-volume mode; WORLD SERIES (LOW) sends them to the cheap-shadow list (one grey factor), (HIGH) to the
 *     two-volume list (level.c, the 0.41 / 0.41 / 0.45 face colour of his in-shadow parameter).
 * OpenCE (source/), CONFIRMED: render/render_objects.c:642-655 the shadow pass draws a LOWER LOD, so the volumes come from the far mesh, never the near tier. */
#ifndef DCE_SHADOW_MESH_H
#define DCE_SHADOW_MESH_H

#include <stdint.h>

#define SM_MAX_VERTS 192     /* welded vertices of a hero's low mesh (the Chief's 153 triangles weld to well under this); more: the hero keeps its limb prisms */
#define SM_MAX_TRIS 320      /* triangles collected */
#define SM_MAX_EDGES 512     /* boundary edges of the nodes (a side each) */
#define SM_MAX_VOLUMES 48    /* skeleton nodes with triangles */
#define SM_WELD_SLOTS 512
#define SM_EDGE_SLOTS 1024
#define SM_VOL_TRIS_MAX (SM_MAX_TRIS + SM_MAX_EDGES)   /* worst case for one hero */
#define SM_PUSH ((500.0f - 1.0f) / 500.0f)   /* Brooks' fShadowZScale: every volume vertex's 1/w times this (a hair behind the surface it starts on) */
#define SM_APEX_REACH 100000000.0f           /* Brooks' apex distance down the screen (fShadowY 100000240 = 1e8 + the 240 line centre), pixels */

typedef struct {
    uint16_t nv, nt, ne;
    uint8_t nvol, full;      /* full: a limit was hit, the hero keeps its limb prisms */
    float v[SM_MAX_VERTS][3];     /* view space */
    float key[SM_MAX_VERTS][3];   /* the weld key: the source (bind) position */
    uint16_t tri[SM_MAX_TRIS][3];
    uint8_t group[SM_MAX_TRIS];
    int16_t weld[SM_WELD_SLOTS];
    uint16_t vtri[SM_MAX_TRIS][3];   /* by volume */
    uint16_t edge[SM_MAX_EDGES][2];
    struct { uint8_t group; uint16_t tri0, tri_n, edge0, edge_n; } vol[SM_MAX_VOLUMES];
} sm_t;

void sm_begin(sm_t *s);
/* One vertex: the view space position and the key (source position, equal bits weld). Returns its id, -1 when full. */
int sm_vertex(sm_t *s, const float key[3], const float view[3]);
/* One triangle of vertex ids owned by skeleton node `group`. 0 when full. */
int sm_triangle(sm_t *s, unsigned a, unsigned b, unsigned c, unsigned group);
/* The volumes: every triangle, grouped by node, and each node's boundary edges (used an odd number of times by its own triangles). Returns the volume count,
 * 0 when there is nothing or a limit was hit (s->full). */
unsigned sm_volumes(sm_t *s);
/* Modifier triangles volume `vol` takes: its triangles and one side per boundary edge. */
unsigned sm_volume_tris(const sm_t *s, unsigned vol);
/* Volume `vol` in screen space: scr[id] the projected vertices (x, y, 1/w already times SM_PUSH), apex the far point (x, y, 1/w). Each triangle, then a side
 * (a, b, apex) per boundary edge. Returns the triangle count (sm_volume_tris). */
unsigned sm_screen_volume(const sm_t *s, unsigned vol, const float (*scr)[3], const float apex[3], float (*out)[3][3]);
/* The apex for a volume whose first vertex projects to `from`: SM_APEX_REACH pixels along the screen direction (dx, dy) (normalised here; straight down the
 * screen, +y, when it is shorter than 1e-3), at depth ref_inv_w (the reference vertex's 1/w times SM_PUSH). */
void sm_apex(const float from[2], float dx, float dy, float ref_inv_w, float apex[3]);

#endif

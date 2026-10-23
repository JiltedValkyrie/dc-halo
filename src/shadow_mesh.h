/* Mesh shadow volumes (OBJECT SHADOWS "WORLD SERIES"): a hero's own posed low-detail mesh turned into PVR cheap-shadow volumes, so the shadow has the
 * silhouette of the body and falls on the body itself. Portable C (no KOS), host tested by tests/shadow_mesh_test.c. level.c collects the mesh
 * (ws_capture) and sends the volumes (ws_send); docs/CAMPAIGN_PRESENTATION.md "World Series shadows" has the trace and the boot checks.
 *
 * Idea credit: John Brooks (X@JBrooksBSI), the World Series Baseball 2K2 character shadows: the posed mesh itself as the shadow, a body-shaped one.
 * Used with permission by John Brooks (third_party/JBrooksBSI/NOTICE.md). The first version of this file followed his Render.c literally (Ren_ShadowStrips: every triangle
 * swept along the light's SCREEN direction to an apex 1e8 px away at the triangle's own depth); measured on Captain Keyes, bind pose, a level camera
 * (tools: ws_holes.py, docs/PERF_NOTES.md "World Series shadows, piece 5"), that sweep shades 0.2 % of the floor and about a third of the body itself, in big
 * triangles (the holes the user saw): his depth slab only reaches a floor seen from above (a baseball camera). So the volumes are the world space ones below: the
 * shadow falls where the light carries it, to the floor plane the caster's ray hit, and the hero's own parts never receive it (level.c: the soft limb shade does
 * that). His colour (the 0.41 / 0.41 / 0.45 face colour) and his softer grey are kept (level.c WS_SHADE_MIN, ws_tint, ws_inside).
 *
 * OpenCE (source/), CONFIRMED:
 *   render/render_objects.c:642-655   the shadow pass draws the model at 0.3 x its level-of-detail pixels: a LOWER LOD, so the volumes come from the far mesh
 *                                     (the Chief's is 153 triangles, docs/CAMPAIGN_PRESENTATION.md), never the near tier.
 *   render/render_objects.c:819-892   the shadow is applied along the shadow vector down to a receiver; only the BSP receives. Volumes follow that vector
 *                                     (objlight L->shadow_dir) and stop past the floor plane the caster's shadow ray hit.
 * Dreamcast adaptation (the user's ruling: WORLD SERIES, 2026-10-22; the object self-shadow is the port's labelled departure, shadow_volume.h):
 *   - the PVR volume needs no light cap tests: a lit triangle is a front cap, a silhouette edge a wall, the lit triangle dropped to the floor the back cap.
 *     Triangles facing away from the light never enter (about half the mesh), edges between two lit triangles never get a wall.
 *   - the cheap-shadow bit is OR across volumes (shadow_volume.h: the limb prisms overlap and read right), but INSIDE one volume the PVR counts crossings,
 *     so two overlapping layers of one volume (an arm over the chest along the light) would cancel. One volume per skeleton node therefore (the lit
 *     triangles of one node, a node's own surface does not overlap itself along the light), welded by bind position so a texture seam is not a wall. */
#ifndef DCE_SHADOW_MESH_H
#define DCE_SHADOW_MESH_H

#include <stdint.h>

#define SM_MAX_VERTS 192     /* welded vertices of a hero's low mesh (the Chief's 153 triangles weld to well under this); more: the hero keeps its limb prisms */
#define SM_MAX_TRIS 320      /* triangles collected (lit or not) */
#define SM_MAX_LIT 160       /* lit triangles */
#define SM_MAX_EDGES 224     /* wall edges */
#define SM_MAX_VOLUMES 48    /* skeleton nodes with lit triangles */
#define SM_WELD_SLOTS 512
#define SM_EDGE_SLOTS 1024
#define SM_VOL_TRIS_MAX (2 * (SM_MAX_LIT + SM_MAX_EDGES))   /* worst case for one hero, all in one volume */
#define SM_BIAS 0.02f        /* HYPOTHESIS (tune at boot): wu the front cap sits inside the body along the light, so the far mesh (coarser than the drawn one) never shadows the
                              * skin it stands for; 6 cm, about the far mesh's worst error. Brooks' trick is the same idea (the volume starts a little behind the surface). */
#define SM_MARGIN 0.15f      /* wu the back cap reaches past the floor plane (shadow_volume.h SV_MARGIN: a step or a bump is still inside) */

typedef struct {
    uint16_t nv, nt, nlit, ne;
    uint8_t nvol, full;      /* full: a limit was hit, the hero keeps its limb prisms */
    float v[SM_MAX_VERTS][3];     /* view space */
    float key[SM_MAX_VERTS][3];   /* the weld key: the source (bind) position */
    uint16_t tri[SM_MAX_TRIS][3];
    uint8_t group[SM_MAX_TRIS];
    int16_t weld[SM_WELD_SLOTS];
    uint16_t lit[SM_MAX_LIT][3];  /* by volume */
    uint16_t edge[SM_MAX_EDGES][2];
    struct { uint8_t group; uint16_t lit0, lit_n, edge0, edge_n; } vol[SM_MAX_VOLUMES];
} sm_t;

void sm_begin(sm_t *s);
/* One vertex: the view space position and the key (source position, equal bits weld). Returns its id, -1 when full. */
int sm_vertex(sm_t *s, const float key[3], const float view[3]);
/* One triangle of vertex ids, in the model's winding (front = (b-a)x(c-a) along the outward normal, level.c back_facing), owned by skeleton node `group`. 0 when full. */
int sm_triangle(sm_t *s, unsigned a, unsigned b, unsigned c, unsigned group);
/* The triangles that face the light (dir: the light's travel direction, view space), the wall edges, the volumes (one per group). Returns the volume count,
 * 0 when nothing is lit or a limit was hit (s->full). */
unsigned sm_light(sm_t *s, const float dir[3]);
/* Modifier triangles volume `vol` takes. */
unsigned sm_volume_tris(const sm_t *s, unsigned vol);
/* Volume `vol` dropped along dir to the plane (point, normal facing the caster): the lit triangles pushed SM_BIAS into the body, their drops to SM_MARGIN past
 * the plane, a wall per edge. Consistently wound (every directed edge matched). Returns the triangle count, 0 when the plane grazes the light (facing under
 * SHADOW_MIN_FACING). out holds sm_volume_tris(). */
unsigned sm_extrude(const sm_t *s, unsigned vol, const float dir[3], const float point[3], const float normal[3], float (*out)[3][3]);

#endif

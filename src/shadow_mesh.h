/* Mesh shadow volumes (OBJECT SHADOWS "WORLD SERIES"): a hero's own posed low-detail mesh turned into PVR cheap-shadow volumes, so the shadow has the
 * silhouette of the body and falls on the body itself. Portable C (no KOS), host tested by tests/shadow_mesh_test.c. level.c collects the mesh
 * (ws_capture) and sends the volumes (ws_send); docs/archive/campaign/CAMPAIGN_PRESENTATION.md "World Series shadows" has the trace and the boot checks.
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
 *   render/render_objects.c:666-679   the shadow pass draws the model at 0.3 x its level-of-detail pixels: a LOWER LOD, so the volumes come from the far mesh
 *                                     (the Chief's is 153 triangles, docs/archive/campaign/CAMPAIGN_PRESENTATION.md), never the near tier.
 *   render/render_objects.c:847-920   the shadow is applied along the shadow vector down to a receiver; only the BSP receives. Volumes follow that vector
 *                                     (objlight L->shadow_dir) and stop past the floor plane the caster's shadow ray hit.
 * Dreamcast adaptation (the user's ruling: WORLD SERIES, 2026-10-22; the object self-shadow is the port's labelled departure, shadow_volume.h):
 *   - the far mesh must fit the caps below, and most characters' far LODs do not (Keyes 208 lit triangles, the Chief 162 against 160, the Halo 2 Chief 4253 vertices: measured
 *     on the a10 / a30 paks, docs/PERF_NOTES.md "World Series shadows, piece 6"), which used to hand them the HEDGEHOG limb prisms (hexagons round 14 node spheres: 0.58 to 0.66 of
 *     the true floor silhouette, no foot offset, a foot only where its node is among the 14 largest). So the walk is CLUSTERED: one vertex per skeleton node and cell of the bind
 *     position (sm_cell_size, the cell a multiple of the model's largest node sphere), at the mean of its members, duplicate triangles dropped. level.c ws_capture takes the
 *     finest cell that fits and remembers it per model; the shadow keeps the body's shape (0.78 to 0.90 of the true silhouette on Keyes and the Chief) and the feet's own
 *     triangles drop to the floor plane, so it starts at the sole.
 *   - the PVR volume needs no light cap tests: a lit triangle is a front cap, a silhouette edge a wall, the lit triangle dropped to the floor the back cap.
 *     Triangles facing away from the light never enter (about half the mesh), edges between two lit triangles never get a wall.
 *   - the PVR modifier receives the posed model as ONE closed volume, like OpenCE's one shadow-model draw.  The old first-corner-bone ownership split
 *     blended skin across arbitrary triangle seams into open limb volumes; their modifier parity made the visible long strips.  Vertices still weld by
 *     bind position so a texture seam is not a wall. */
#ifndef DCE_SHADOW_MESH_H
#define DCE_SHADOW_MESH_H

#include <stdint.h>

#define SM_MAX_VERTS 192     /* welded vertices of a hero's low mesh (the Chief's 153 triangles weld to well under this); more: the hero keeps its limb prisms */
#define SM_MAX_TRIS 320      /* triangles collected (lit or not) */
#define SM_MAX_LIT 100       /* lit triangles. With the walls (SM_MAX_EDGES) a hero is 2 x (lit + edges) modifier triangles, at most 560 against level.c SV_FRAME_TRIS 1536: two heroes fit whole, the limb prisms (280) take the rest */
#define SM_MAX_EDGES 180     /* wall edges */
#define SM_MAX_VOLUMES 48    /* generic groups; posed model capture uses one */
#define SM_WELD_SLOTS 512
#define SM_EDGE_SLOTS 1024
#define SM_TRI_SLOTS 1024    /* duplicate triangle test (a clustered mesh only) */
#define SM_CELL_LEVELS 8     /* sm_cell_size: level 0 welds by the exact bind position (the first version), 1..7 cluster */
#define SM_VOL_TRIS_MAX (8 * SM_MAX_LIT)   /* worst case for one hero: a closed prism (sm_prisms, 8 triangles) per lit triangle; the old one-volume form was 2 x (lit + edges) */
#define SM_BIAS 0.02f        /* HYPOTHESIS (tune at boot): wu the front cap sits inside the body along the light, so the far mesh (coarser than the drawn one) never shadows the
                              * skin it stands for; 6 cm, about the far mesh's worst error. Brooks' trick is the same idea (the volume starts a little behind the surface). */
#define SM_MARGIN 0.15f      /* wu the back cap reaches past the floor plane (shadow_volume.h SV_MARGIN: a step or a bump is still inside) */
#define SM_LAYER_LIFT 0.02f  /* DEPARTURE (Halo's ground is uneven, SoulCalibur's ring is its plane y = 0): wu CALIBUR's layer (sm_layer) floats over the floor plane, so the floor
                              * under it is behind it and a bump under 6 cm still takes it. Kept small: everything behind the layer from the camera is shadowed, so a camera
                              * h wu over the floor at d wu sees the shadow slide lift x d / (h - lift) away (0.12, the old slab's top, slid it 0.24 wu at h 0.62, d 1; 0.02: 0.03) */
#define SM_LAYER_STRETCH 0.5f   /* SoulCalibur's cap on the slide along a low light: the matrix divides by max(|L.y|, 0.5) (1ST_READ.BIN 0x8c03ec12..0x8c03ec3a), so a
                                 * shadow is never pushed more than twice its height; ours divides by max(facing, 0.5) */

typedef struct {
    uint16_t nv, nt, nlit, ne;
    uint8_t nvol, full;      /* full: a limit was hit (ws_capture then tries a coarser cell, else the hero keeps its limb prisms) */
    float cell;              /* > 0: clustering (sm_begin_cell): vertices of one node and cell merge at their mean, duplicate triangles are dropped */
    float v[SM_MAX_VERTS][3];     /* view space */
    float key[SM_MAX_VERTS][3];   /* the weld key: the source (bind) position */
    uint16_t tri[SM_MAX_TRIS][3];
    uint8_t group[SM_MAX_TRIS];
    int16_t weld[SM_WELD_SLOTS];
    uint8_t cnt[SM_MAX_VERTS];    /* members merged into each vertex (clustering) */
    int16_t tslot[SM_TRI_SLOTS];  /* triangle index in that slot, -1 empty (clustering) */
    uint16_t lit[SM_MAX_LIT][3];  /* by volume */
    uint16_t edge[SM_MAX_EDGES][2];
    struct { uint8_t group; uint16_t lit0, lit_n, edge0, edge_n; } vol[SM_MAX_VOLUMES];
} sm_t;

/* What sm_prisms and sm_layer read of a lit mesh: level.c keeps its frame's casters in these (3.1 KB each) and walks a capture in one sm_t (11.9 KB). */
typedef struct {
    uint16_t nv, nlit;
    uint8_t nvol;
    float v[SM_MAX_VERTS][3];
    uint16_t lit[SM_MAX_LIT][3];
    struct { uint16_t lit0, lit_n; } vol[SM_MAX_VOLUMES];
} sm_lit_t;
/* The vertices, lit triangles and volumes of s (after sm_light) into d; only the used rows are copied. */
void sm_lit_copy(sm_lit_t *d, const sm_t *s);

void sm_begin(sm_t *s);
/* sm_begin for a clustered walk: cell is sm_cell_size()'s edge in model units, 0 = sm_begin. */
void sm_begin_cell(sm_t *s, float cell);
/* The cell edge of `level` (0..SM_CELL_LEVELS - 1) for a model whose largest node sphere has radius `unit`: 0 at level 0 (exact weld), then 0.16 .. 1.4 x unit, strictly growing. */
float sm_cell_size(unsigned level, float unit);
/* The weld key of a source (bind) position owned by skeleton node `node`: the position itself when cell is 0, else the node and the cell's integer coordinates (exact in a float). */
void sm_cell_key(float cell, unsigned node, const float p[3], float key[3]);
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
/* WORLD SERIES, Brooks' way (third_party/JBrooksBSI/WorldSeries2K2/Render.c Ren_ShadowStrips: every model triangle is its OWN closed modifier volume): one closed
 * prism per lit triangle of volume vol, SM_PRISM_TRIS (8) triangles each, in order: the top cap, the bottom cap, the three walls, from the body (SM_BIAS inside it)
 * to the floor plane plus SM_MARGIN. Sent as one PVR volume each, they are OR-ed, so two layers that overlap along the light (an arm over the chest) can never
 * cancel by parity, which is what made the triangle holes of the one-volume-per-body version. 0: a grazing plane. */
#define SM_PRISM_TRIS 8u
unsigned sm_prisms(const sm_lit_t *s, unsigned vol, const float dir[3], const float point[3], const float normal[3], float (*out)[3][3]);
/* CALIBUR as SoulCalibur draws it (her ask 2026-11-03, "copy exactly how SoulCalibur does its shadows"; Soulcalibur (USA) 1ST_READ.BIN, base 0x8C010000, read only):
 * CONFIRMED in the code: the fighter's mesh times a planar projection (0x8c03ebd6..0x8c03ec48: x += y Lx / m, z += y Lz / m, y = 0, m = max(|Ly|, 0.5)) is flattened
 * onto the floor; one triangle winding survives a signed area test and each goes out as one 64 B modifier triangle after ONE header, PCW 0x81800031 / ISP 0x20000000
 * (volume instruction "inside last polygon", 0x8c03da98 -> 0x8c03cd18). HYPOTHESIS (the PVR's rule, not measured): every triangle so closes its own volume, a pixel
 * behind it is shadowed, the volumes OR. Here: every lit triangle of volume vol projected along dir onto the plane (point, normal facing the caster), the slide along the
 * plane divided by max(facing, SM_LAYER_STRETCH) as SoulCalibur's m, lifted SM_LAYER_LIFT (a DEPARTURE: Halo's ground is not one plane). ONE triangle each, no cap, no
 * walls; a vertex under the plane projects up to it. Returns the triangle count (the volume's lit triangles), 0 when the plane grazes the light. */
unsigned sm_layer(const sm_lit_t *s, unsigned vol, const float dir[3], const float point[3], const float normal[3], float (*out)[3][3]);

#endif

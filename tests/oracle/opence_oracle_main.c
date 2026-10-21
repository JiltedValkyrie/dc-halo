/* Golden vector generator: OpenCE's OWN collision code, compiled on the host.
 *
 * Built by tests/oracle/opence_oracle.py as ONE translation unit:
 *   - physics/collision_features.c        included verbatim from the OpenCE tree (features, feature tests)
 *   - opence_extract.inc                   functions and structs copied out of OpenCE's physics/collision_bsp.c, physics/collisions.c, math/real_math.c and
 *                                          units/bipeds.c BY NAME with brace matching (no edits): collision_bsp_test_sphere and its walk, collision_move_point,
 *                                          collision_move_pill, collision_get_features_in_sphere, collision_fix_pill, biped_update_physics ...
 *   - this file: the stubs for what those call outside collision (object clusters, logging, asserts, the biped definition accessors) and a loader
 *     that fills OpenCE's `struct collision_bsp` from a raw table dump (the OCEB file tests/test_bipmove.py writes from the map's sbsp)
 *
 * Host: 64 bit MinGW or Linux gcc. OpenCE is written for 32 bit (`long` is 4 bytes, tag blocks hold 32 bit pointers). MinGW-w64 keeps `long` at 4 bytes;
 * the only 64 bit effect is the size of the pointers inside struct tag_block, and the OpenCE size asserts that count them are skipped. A Linux x86-64 gcc
 * would need -Dlong=int-style care (tests/oracle/README text in opence_oracle.py): use MinGW or `gcc -m32` there.
 *
 * Cases (stdin or file, one per line), results on stdout:
 *   Q cx cy cz r                         collision_bsp_test_sphere  ->  "Q S <surfaces> | V <vertices> | E <edges> | L <leaves>"  (sbsp indices, discovery order)
 *   M px py pz vx vy vz height radius n  collision_move_pill, n = maximum collisions
 *                                        ->  "M count pos(3) vel(3)" then per collision "H t point(3) n(3) d surface flags breakable material"
 *   P ...                                biped_update_physics (see run_physics)
 *   L n0 d0 n1 d1 / K n0 d0 n1 d1 n2 d2  line_from_planes3d / point_from_planes3d  ->  "L ok point(3) direction(3)" / "K ok point(3)"
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#include "cseries.h"
#include "tag_files/tag_groups.h"
#include "math/real_math.h"
#include "collision_bsp.h"
#include "collision_bsp_definitions.h"
#include "collision_features.h"
#include "opence_collision_flags.inc"   /* the _collision_test_* enum from collisions.h (the header itself pulls in the object system) */
#include "cseries/errors.h"
#include "opence_usage.inc"            /* enums extracted from collision_usage.h, breakable_surfaces.h */

/* ---------- what OpenCE's collision code calls outside itself */

short global_current_collision_user_depth;
short global_current_collision_users[32];
boolean debug_collision_skip_objects;
boolean debug_collision_skip_vectors;
static struct collision_bsp g_bsp;
#define global_collision_bsp (&g_bsp)
static struct structure_bsp { int unused; } g_structure;

struct collision_bsp *global_collision_bsp_get(void) { return &g_bsp; }
struct structure_bsp *global_structure_bsp_get(void) { return &g_structure; }
byte *breakable_surface_flags_get(void) { static byte flags[256 / 8 + 8]; memset(flags, 0xFF, sizeof flags); return flags; }   /* every breakable surface intact */
void collision_log_usage(short f) { (void)f; }
void collision_log_start_time(void *t) { (void)t; }
void collision_log_end_time(short f, long long t) { (void)f; (void)t; }
void display_assert(char *information, char *file, long line, boolean fatal) { fprintf(stderr, "OpenCE assert: %s (%s:%ld)\n", information ? information : "?", file, line); (void)fatal; }
void system_exit(long code) { fprintf(stderr, "OpenCE system_exit(%ld)\n", code); exit(3); }
void halt_and_catch_fire(void) { exit(4); }
void error(short type, const char *format, ...) { (void)type; (void)format; }
void *tag_block_get_element_with_size(struct tag_block const *block, long index, long element_size) { (void)block; (void)index; (void)element_size; fprintf(stderr, "tag block element out of range\n"); exit(5); }
void *tag_empty_data(void) { static char zeros[256]; return zeros; }
/* objects: never reached (the structure part of collision_get_features_in_sphere only), the oracle has no objects */
long collision_cluster_index_from_leaf(long leaf) { (void)leaf; return 0; }
void structure_cluster_marker_begin(void) { }
boolean structure_cluster_mark(short cluster) { (void)cluster; return 0; }
void structure_cluster_marker_end(void) { }
void object_marker_begin(void) { }
void object_marker_end(void) { }
boolean object_mark_function(long object) { (void)object; return 0; }
long cluster_get_first_collideable_object(long *reference, short cluster) { (void)reference; (void)cluster; return NONE; }
long cluster_get_next_collideable_object(long *reference) { (void)reference; return NONE; }
boolean object_bounds_cache_out_of_reach(long object, real_point3d const *center, real radius) { (void)object; (void)center; (void)radius; return 1; }
void object_get_features_in_sphere(unsigned long flags, long object, real_point3d const *center, real radius, real height, real width, long ignore, struct collision_feature_list *features) {
    (void)flags; (void)object; (void)center; (void)radius; (void)height; (void)width; (void)ignore; (void)features;
}
/* collision_features.c with a matrix (objects only): never reached with matrix == NULL */
real_point3d *matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *r) { (void)m; (void)p; (void)r; exit(6); }
real_vector3d *matrix4x3_transform_vector(real_matrix4x3 const *m, real_vector3d const *p, real_vector3d *r) { (void)m; (void)p; (void)r; exit(6); }
real_plane3d *matrix4x3_transform_plane(real_matrix4x3 const *m, real_plane3d const *p, real_plane3d *r) { (void)m; (void)p; (void)r; exit(6); }

/* cseries, real_math and render_debug symbols the extracted code touches */
char temporary[256];
char *csprintf(char *buffer, char *format, ...) { (void)format; return buffer; }
void *csmemcpy(void *d, const void *s, unsigned long n) { return __builtin_memcpy(d, s, n); }
void *csmemset(void *d, long c, unsigned long n) { return __builtin_memset(d, (int)c, n); }
long csmemcmp(const void *a, const void *b, unsigned long n) { return __builtin_memcmp(a, b, n); }
void *debug_malloc(unsigned int size, boolean clear, const char *file, long line) { (void)clear; (void)file; (void)line; return calloc(1, size); }
const union real_argb_color *global_real_argb_red, *global_real_argb_green, *global_real_argb_blue;
const real_vector3d *global_up3d, *global_down3d, *global_forward3d, *global_zero_vector3d;
void render_debug_sphere(boolean immediate, real_point3d const *center, real radius, real_argb_color const *color) { (void)immediate; (void)center; (void)radius; (void)color; }
void render_debug_cylinder(boolean immediate, real_point3d const *base, real_vector3d const *height, real width, real_argb_color const *color) { (void)immediate; (void)base; (void)height; (void)width; (void)color; }
void render_debug_line(boolean immediate, real_point3d const *point0, real_point3d const *point1, real_argb_color const *color) { (void)immediate; (void)point0; (void)point1; (void)color; }
#include "opence_projection.inc"        /* global_projection3d_mappings from real_math.c */

#include "opence_collision_bsp.inc"     /* extracted from collision_bsp.c */
#include "opence_math.inc"              /* extracted from real_math.c */
#include "opence_collisions.inc"        /* extracted from collisions.c */
#include "opence_features_c.inc"        /* collision_features.c verbatim (an include of the OpenCE file) */

/* the environment biped_update_physics (units/bipeds.c) is compiled in: only the members and functions it touches, none reached with a level-only BSP, objects NONE */
boolean debug_biped_skip_collision, debug_biped_physics, collision_debug_repeat;
real_point3d collision_debug_point; real_vector3d collision_debug_vector; real collision_debug_length, collision_debug_width, collision_debug_height;
struct object_datum { long definition_index; struct { real_vector3d translational_velocity; short type; long owner_player_index; } object; };
struct machine_definition { struct { unsigned long flags; long elevator_node_index; } machine; };
struct biped_datum { long definition_index; struct { long player_index; } unit; };
struct biped_definition { struct { unsigned long flags; real collision_radius; real collision_height_standing; } biped; };
static struct biped_datum g_biped;
static struct biped_definition g_biped_definition;
enum { _object_type_vehicle = 1, _object_mask_scenery = 1 << 6, _object_mask_machine = 1 << 7, _machine_never_appears_locked_bit = 0 };
static struct object_datum *object_get(long index) { static struct object_datum d; (void)index; return &d; }
static struct object_datum *object_try_and_get_and_verify_type(long index, unsigned long mask) { (void)index; (void)mask; return NULL; }
static short object_get_type(long index) { (void)index; return 0; }
static struct machine_definition *machine_definition_get(long index) { static struct machine_definition d; (void)index; return &d; }
static struct biped_datum *biped_get(long index) { (void)index; return &g_biped; }
static struct biped_definition *biped_definition_get(long index) { (void)index; return &g_biped_definition; }
#include "opence_bipeds.inc"            /* extracted from bipeds.c / physics.c */


/* ---------- the loader: OCEB = "OCEB", 8 counts, then the raw tables in the order of struct collision_bsp (collision_bsp.py / tests/test_bipmove.py dump_oceb) */

static void *slurp(FILE *f, size_t n) { void *p = malloc(n ? n : 1); if (n && fread(p, 1, n, f) != n) { fprintf(stderr, "short OCEB\n"); exit(2); } return p; }
static void fill(struct tag_block *b, long count, void *address) { b->count = count; b->address = address; b->definition = NULL; }

static void load_bsp(const char *path) {
    FILE *f = fopen(path, "rb");
    uint32_t c[8];
    char magic[4];
    if (!f || fread(magic, 1, 4, f) != 4 || memcmp(magic, "OCEB", 4) || fread(c, 4, 8, f) != 8) { fprintf(stderr, "cannot read %s\n", path); exit(2); }
    static const size_t size[8] = { 12, 16, 8, 8, 20, 12, 24, 16 };
    struct tag_block *blocks[8] = { &g_bsp.bsp3d.nodes, &g_bsp.bsp3d.planes, &g_bsp.leaves, &g_bsp.bsp2d_references, &g_bsp.bsp2d.nodes, &g_bsp.surfaces, &g_bsp.edges, &g_bsp.vertices };
    for (int i = 0; i < 8; i++)
        fill(blocks[i], (long)c[i], slurp(f, size[i] * c[i]));
    fclose(f);
}

static void print_hits(short count, struct collision_plane *hits) {
    for (short i = 0; i < count; i++)
        printf("H %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %ld %d %d %d\n", hits[i].t, hits[i].point.x, hits[i].point.y, hits[i].point.z, hits[i].plane.n.i, hits[i].plane.n.j, hits[i].plane.n.k,
               hits[i].plane.d, hits[i].surface_index, hits[i].flags, hits[i].breakable_surface_index, hits[i].material_index);
}

#include "opence_cases.inc"             /* P: biped_update_physics, only when the biped part could be extracted */

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: opence_oracle <tables.oceb> <cases.txt>\n"); return 2; }
    static real_vector3d up, down, forward, zero;
    up.i = 0; up.j = 0; up.k = 1; down.i = 0; down.j = 0; down.k = -1; forward.i = 1; forward.j = 0; forward.k = 0; zero.i = zero.j = zero.k = 0;
    global_up3d = &up; global_down3d = &down; global_forward3d = &forward; global_zero_vector3d = &zero;
    global_current_collision_user_depth = 1;   /* the game always runs inside a collision user (the asserts expect > 1 on leaving one) */
    load_bsp(argv[1]);
    FILE *cases = fopen(argv[2], "r");
    if (!cases) return 2;
    char line[512];
    while (fgets(line, sizeof line, cases)) {
        char kind = line[0];
        if (kind == 'Q') {
            real_point3d c; real r;
            static struct collision_bsp_test_sphere_result res;
            sscanf(line + 1, "%f %f %f %f", &c.x, &c.y, &c.z, &r);
            collision_bsp_test_sphere(&g_bsp, MAXIMUM_BREAKABLE_SURFACES_PER_MAP, breakable_surface_flags_get(), &c, r, &res);
            printf("Q S");
            for (long i = 0; i < res.surface_count; i++) printf(" %ld", res.surface_indices[i]);
            printf(" | V");
            for (long i = 0; i < res.vertex_count; i++) printf(" %ld", res.vertex_indices[i]);
            printf(" | E");
            for (long i = 0; i < res.edge_count; i++) printf(" %ld", res.edge_indices[i]);
            printf(" | L");
            for (long i = 0; i < res.leaf_count; i++) printf(" %ld", res.leaf_indices[i]);
            printf("\n");
        } else if (kind == 'M') {
            real_point3d p; real_vector3d v; real height, radius; int maxc;
            struct collision_plane hits[16];
            real_point3d np; real_vector3d nv;
            sscanf(line + 1, "%f %f %f %f %f %f %f %f %d", &p.x, &p.y, &p.z, &v.i, &v.j, &v.k, &height, &radius, &maxc);
            memset(hits, 0, sizeof hits);
            short n = collision_move_pill(_collision_test_for_bipeds_living_flags, &p, &v, height, radius, NONE, &np, &nv, (short)maxc, hits);
            printf("M %d %.9g %.9g %.9g %.9g %.9g %.9g\n", n, np.x, np.y, np.z, nv.i, nv.j, nv.k);
            print_hits(n, hits);
        } else if (kind == 'T') {   /* depth of the deepest feature at p (collision_features_test_point), features gathered like collision_fix_pill */
            real_point3d p, center; real height, width;
            static struct collision_feature_list features;
            struct collision_plane c;
            sscanf(line + 1, "%f %f %f %f %f", &p.x, &p.y, &p.z, &height, &width);
            center.x = p.x; center.y = p.y; center.z = height * 0.5f + p.z;
            collision_get_features_in_sphere(_collision_test_for_bipeds_living_flags, &center, height * 0.5f + 0.1f + width, height, width, NONE, &features);
            printf("T %.9g\n", collision_features_test_point(&features, &p, &c) ? c.t : 0.0f);
        } else if (kind == 'F') {   /* collision_fix_pill: the nearest legal rest for a pill base inside geometry */
            real_point3d p, np; real distance, height, width;
            sscanf(line + 1, "%f %f %f %f %f %f", &p.x, &p.y, &p.z, &distance, &height, &width);
            np = p;
            boolean ok = collision_fix_pill(_collision_test_for_bipeds_living_flags, &p, distance, height, width, NONE, &np);
            printf("F %d %.9g %.9g %.9g\n", (int)ok, np.x, np.y, np.z);
        } else if (kind == 'P') {
            run_physics(line + 1);
        } else if (kind == 'L') {   /* line_from_planes3d: nx ny nz d (x2) -> "L ok point(3) direction(3)" */
            real_plane3d a, b; real_point3d pt; real_vector3d dir;
            memset(&pt, 0, sizeof pt); memset(&dir, 0, sizeof dir);
            sscanf(line + 1, "%f %f %f %f %f %f %f %f", &a.n.i, &a.n.j, &a.n.k, &a.d, &b.n.i, &b.n.j, &b.n.k, &b.d);
            boolean ok = line_from_planes3d(&a, &b, &pt, &dir);
            printf("L %d %.9g %.9g %.9g %.9g %.9g %.9g\n", (int)ok, pt.x, pt.y, pt.z, dir.i, dir.j, dir.k);
        } else if (kind == 'K') {   /* point_from_planes3d: nx ny nz d (x3) -> "K ok point(3)" */
            real_plane3d a, b, c; real_point3d pt;
            memset(&pt, 0, sizeof pt);
            sscanf(line + 1, "%f %f %f %f %f %f %f %f %f %f %f %f", &a.n.i, &a.n.j, &a.n.k, &a.d, &b.n.i, &b.n.j, &b.n.k, &b.d, &c.n.i, &c.n.j, &c.n.k, &c.d);
            boolean ok = point_from_planes3d(&a, &b, &c, &pt);
            printf("K %d %.9g %.9g %.9g\n", (int)ok, pt.x, pt.y, pt.z);
        }
    }
    fclose(cases);
    return 0;
}

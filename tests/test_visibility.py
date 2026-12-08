import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
import convert_collision as converter


def host_gcc():
    """A real gcc: MINGW_BIN (env, then config/config.local; the tools/cc_shim order), else gcc on PATH. No gcc at all is an error, not a skip."""
    bin_dir = os.environ.get('MINGW_BIN')
    cfg = ROOT / 'config' / 'config.local'
    if not bin_dir and cfg.is_file():
        for line in cfg.read_text(encoding='utf-8', errors='replace').splitlines():
            if line.startswith('MINGW_BIN='):
                bin_dir = line.split('=', 1)[1].strip() or None
    if bin_dir:
        for name in ('gcc.exe', 'gcc'):
            if (Path(bin_dir) / name).is_file():
                return str(Path(bin_dir) / name)
    found = shutil.which('gcc')
    if found:
        return found
    raise AssertionError('no host gcc: set MINGW_BIN in config/config.local')


class VisibilityTests(unittest.TestCase):
    def test_leaf_export(self):
        blob = bytearray(512)
        struct.pack_into('<III', blob, 224, 3, 352, 0)
        struct.pack_into('<I', blob, 308, 2)
        struct.pack_into('<IIII', blob, 320, 8, 0, 0, 416)
        struct.pack_into('<II', blob, 416, 1, 2)
        for i, cluster in enumerate((1, 0, -1)):
            struct.pack_into('<h', blob, 352 + 16*i + 8, cluster)
        result = converter.convert_pvs(blob)
        self.assertEqual(result[:20], b'DCPV' + struct.pack('<4I', 2, 1, 1, 2))
        self.assertEqual(result[20:], b'DCLF' + struct.pack('<I3h', 3, 1, 0, -1))
        struct.pack_into('<h', blob, 360, 2)
        with self.assertRaises(ValueError):
            converter.convert_pvs(blob)

    def test_overlapping_rooms_use_one_leaf(self):
        cc = host_gcc()
        source = (ROOT / 'src/level.c').read_text()
        # cluster_at only: the F-BSP-CHUNKS block (level.c bsp_chunk_*) sits between it and the screen rectangle, and compute_visibility does not use it
        cluster = source[source.index('static int cluster_at(const float p[3]) {'):source.index('/* F-BSP-CHUNKS: is this point inside')]
        compute =source[source.index('static void compute_visibility(void) {'):source.index('static int chunk_in_view')]
        portal = source[source.index('static int screen_rect('):source.index('static void compute_visibility(void) {')]
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#define LEVEL_HOT   /* src/level_opt.h, LEVEL_MODELS_O3 off */
static uint32_t counts[7]={0,2}, pvs_count=2, pvs_words=1, rows[2]={1,2}, *pvs=rows;
static int16_t map[2]={1,0}, *leaf_clusters=map;
static uint32_t leaf_cluster_count=2;
static float cam[3], cluster_lo[256][3], cluster_hi[256][3];
static uint8_t visible[256], has_rect[256];
static uint32_t vis_bits[8];
static uint32_t portal_adj_start[257]={0,1,2}; static uint16_t portal_adj_buf[2]={0,0}, *portal_adj_items=portal_adj_buf;
static int portal_cull=1, portal_rects_on, portal_incomplete;
static uint32_t prof_portal_overruns, prof_rect_rejected, prof_rect_bypassed, prof_clip_emit;
static uint32_t portal_walks;
static uint32_t vis_pvs_f, vis_portal_f;   /* VERBOSE VIS counters compute_visibility fills */
static int vis_home_f = -1;
static uint8_t walk_open[256];   /* F1: entered and not returned normally (level.c portal_walk) */
static uint8_t walk_skipped[256];   /* A1: a walk refused after the overrun (level.c portal_walk) */
static int walk_mode = 1, cinema_mode = 0;   /* A5: the gameplay camera test in compute_visibility */
static struct { int on, have; } scam;
static int cam_home_last = -1;   /* F3: the last valid home cluster (level.c compute_visibility) */
static int door_gates_portal(uint32_t portal) { (void)portal; return 0; }   /* closed-door gate (portal_door.h): none shut here */
static void door_gate_frame(void) {}
static uint32_t vis_pvs_bits[8];   /* the home PVS as bits (the leak rule stays inside it) */
#define PORTAL_DEPTH 16
#define PORTAL_WALK_MAX 1024
typedef struct {int front,back; uint32_t first_vert,vert_count;} bsp_portal;
static bsp_portal portals[1]={{0,1,0,3}};
static float verts[9]={-.5f,-.5f,-2, .5f,-.5f,-2, 0,.5f,-2};
static const float *portal_verts=verts;
static float cluster_rect[256][4], focal=240, xsq=1, view_half_w=320, near_z=.01f;
/* Identity view: test input already in eye coordinates. */
typedef struct {float x,y,z;} shz_vec3_t;
static int view_mat;
static void shz_xmtrx_load_3x4(const int *m) {(void)m;}
static shz_vec3_t shz_vec3_init(float x,float y,float z) {return (shz_vec3_t){x,y,z};}
static shz_vec3_t shz_xmtrx_transform_point3(shz_vec3_t v) {return v;}
static float shz_invf_fsrra(float z) {return 1/z;}
static float shz_invf(float z) {return 1/z;}
static float shz_fminf(float a, float b) {return a < b ? a : b;}
static float shz_fmaxf(float a, float b) {return a > b ? a : b;}
static int leaf;
static int coll_point_leaf(const float p[3]) {(void)p; return leaf;}
'''
        harness += cluster + portal + compute + r'''
int main(void) {
    /* Both room boxes contain the eye; the BSP identifies room 1. */
    for(int c=0;c<2;c++) for(int k=0;k<3;k++) {cluster_lo[c][k]=-1;cluster_hi[c][k]=1;}
    compute_visibility(); assert(!visible[0] && visible[1]);
    counts[5]=1; counts[6]=3;
    compute_visibility(); assert(!visible[0] && visible[1]);
    leaf=1; compute_visibility(); assert(visible[0] && !visible[1]);
    rows[0]=rows[1]=3;
    compute_visibility(); assert(visible[0] && !visible[1]); /* rear portal */
    verts[2]=verts[5]=verts[8]=2;
    compute_visibility(); assert(visible[0] && visible[1]); /* forward opening */
    verts[2]=-2;
    compute_visibility(); assert(visible[0] && visible[1]); /* eye-plane crossing */
    /* F3: a camera in no leaf keeps the last valid home (cluster 0 from the leaf=1 call above), not every cluster; rectangles stay on */
    leaf=-1; compute_visibility(); assert(visible[0] && visible[1] && portal_rects_on);
    rows[0]=1; rows[1]=2; leaf=-1; compute_visibility(); assert(visible[0] && !visible[1]);
    leaf=1; compute_visibility(); assert(visible[0] && !visible[1]);
    cinema_mode=1; leaf=-1; compute_visibility(); assert(visible[0] && visible[1]); /* A5: a cutscene camera in no leaf keeps every cluster (no reuse) */
    cinema_mode=0;
    leaf_clusters=0; compute_visibility(); assert(visible[0] && visible[1]);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'visibility.c'
            path.write_text(harness)
            exe = Path(tmp) / 'visibility.exe'
            subprocess.run([cc, '-std=c11', '-fasm', '-Wall', '-Wextra', str(path), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_object_clusters_flood_through_portals(self):
        """OpenCE structure_clusters_in_sphere: an object belongs to its own cluster and to every cluster its bounding sphere
        reaches through a portal polygon; a cluster box that merely overlaps the sphere (a room behind a wall) is not reached."""
        cc = host_gcc()
        source = (ROOT / 'src/level.c').read_text()
        body =source[source.index('static int sphere_meets_portal('):source.index('static void placement_visibility(')]
        harness = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "portal_door.h"   /* portal_sphere_meets and the real SH4ZAM (level.c sphere_meets_portal calls it) */
typedef struct { int16_t front, back; uint32_t first_vert, vert_count; float centroid[3]; uint32_t pad; } bsp_portal;
/* three rooms in a row along x: 0 | portal at x=1 | 1 | portal at x=3 | 2 ; room 3 beside room 1 with no portal */
static bsp_portal portals[2]={{0,1,0,4,{1,0,0},0},{1,2,4,4,{3,0,0},0}};
static float verts[24]={1,-1,-1, 1,1,-1, 1,1,1, 1,-1,1,   3,1,-1, 3,-1,-1, 3,-1,1, 3,1,1};   /* second one wound the other way */
static const float *portal_verts=verts;
static uint32_t counts[7]={0,4,0,0,0,2,8};
'''
        harness += body + r'''
int main(void) {
    uint32_t reach[8];
    float p[3]={0,0,0};
    clusters_in_sphere(1,p,0.5f,reach); assert(reach[0]==2u);               /* small, in room 1 only */
    p[0]=1.2f; clusters_in_sphere(1,p,0.5f,reach); assert(reach[0]==3u);     /* through the x=1 portal into room 0 */
    p[0]=2.8f; clusters_in_sphere(1,p,0.5f,reach); assert(reach[0]==6u);     /* the other winding: room 2 */
    p[0]=2.0f; clusters_in_sphere(1,p,1.5f,reach); assert(reach[0]==7u);     /* both, never room 3 (no portal) */
    p[0]=1.2f; p[1]=1.8f; clusters_in_sphere(1,p,0.5f,reach); assert(reach[0]==2u);   /* beside the opening: plane cut, polygon missed */
    p[1]=1.3f; clusters_in_sphere(1,p,0.5f,reach); assert(reach[0]==3u);     /* circle clips the edge */
    clusters_in_sphere(-1,p,0.5f,reach); assert(reach[0]==0u);
    clusters_in_sphere(1,p,0.0f,reach); assert(reach[0]==2u);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'clusters.c'
            path.write_text(harness)
            exe = Path(tmp) / 'clusters.exe'
            subprocess.run([cc, '-std=gnu17', '-Wall', '-Wextra', '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'third_party/SH4DER-PVR/third_party/sh4zam/include'), str(path), '-lm', '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


# Runtime harness for portal_walk / compute_visibility (A1, A3, A5). The two functions are cut out of src/level.c; the globals and the SH4ZAM
# calls they need are stubbed here (the identity view: the test's points are already in eye space). Clusters: cluster 0 is the camera's box (+-1),
# the others sit far away (100), so the legacy box path finds home 0 and the PVS (all rows set) is what the walk narrows.
CULL_HEAD = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PORTAL_WALK_MAX 4096
#define LEVEL_HOT   /* src/level_opt.h, LEVEL_MODELS_O3 off */
static uint32_t counts[7];
static uint32_t pvs_count, pvs_words = 1; static uint32_t rows[256]; static uint32_t *pvs = rows;
static int16_t *leaf_clusters = 0; static uint32_t leaf_cluster_count = 0;
static int leaf;
static int coll_point_leaf(const float p[3]) {(void)p; return leaf;}
static float cam[3], cluster_lo[256][3], cluster_hi[256][3];
static uint8_t visible[256], has_rect[256];
static uint32_t vis_bits[8], vis_pvs_bits[8];
static uint32_t portal_adj_start[257]; static uint16_t portal_adj_buf[64]; static uint16_t *portal_adj_items = portal_adj_buf;
static int portal_cull = 1, portal_rects_on, portal_incomplete;
static uint32_t prof_portal_overruns, prof_rect_rejected, prof_rect_bypassed, prof_clip_emit, portal_walks;
static uint32_t vis_pvs_f, vis_portal_f; static int vis_home_f = -1;
static uint8_t walk_open[256], walk_skipped[256];
static int cam_home_last = -1;
static int walk_mode = 1, cinema_mode = 0;
static struct { int on, have; } scam;
static int door_gates_portal(uint32_t portal) {(void)portal; return 0;}
static void door_gate_frame(void) {}
typedef struct {int front, back; uint32_t first_vert, vert_count;} bsp_portal;
static bsp_portal portals[16];
static float verts[16 * 12];   /* quad p at verts[p * 12]: first_vert 4 * p */
static const float *portal_verts = verts;
static float cluster_rect[256][4], focal = 240, xsq = 1, view_half_w = 320, near_z = 0.01f;
typedef struct {float x, y, z;} shz_vec3_t;
static int view_mat;
static void shz_xmtrx_load_3x4(const int *m) {(void)m;}
static shz_vec3_t shz_vec3_init(float x, float y, float z) {shz_vec3_t v = {x, y, z}; return v;}
static shz_vec3_t shz_xmtrx_transform_point3(shz_vec3_t v) {return v;}
static float shz_invf_fsrra(float z) {return 1.0f / z;}
static float shz_invf(float z) {return 1.0f / z;}
static float shz_fminf(float a, float b) {return a < b ? a : b;}
static float shz_fmaxf(float a, float b) {return a > b ? a : b;}
static void quad(int p, float x0, float x1, float y0, float y1) {
    float q[12] = {x0, y0, 2, x1, y0, 2, x1, y1, 2, x0, y1, 2};
    memcpy(&verts[p * 12], q, sizeof q);
}
'''


def cull_program(depth, body):
    """A C program: PORTAL_DEPTH, the stubs, the three level.c functions, and main() = body."""
    source = (ROOT / 'src/level.c').read_text()
    cluster = source[source.index('static int cluster_at(const float p[3]) {'):source.index('/* F-BSP-CHUNKS: is this point inside')]   # cluster_at only (see test_overlapping_rooms_use_one_leaf)
    portal = source[source.index('static int screen_rect('):source.index('static void compute_visibility(void) {')]
    compute = source[source.index('static void compute_visibility(void) {'):source.index('static int chunk_in_view')]
    return '#define PORTAL_DEPTH %d\n' % depth + CULL_HEAD + cluster + portal + compute + '\nint main(void) {\n' + body + '\n    return 0;\n}\n'


class CullWalkRuntime(unittest.TestCase):
    def _run(self, depth, body):
        cc = host_gcc()
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'walk.c'
            path.write_text(cull_program(depth, body))
            exe = Path(tmp) / 'walk.exe'
            subprocess.run([cc, '-std=c11', '-fasm', '-Wall', '-Wno-unused-variable', '-Wno-unused-function', str(path), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_a1_route_after_overrun_widens_the_narrow_cluster(self):
        # OpenCE has no depth cap (docs/archive/graphics/CULLING.md "Cull leaks"); this port's depth 3 here forces the overrun. Six clusters, the
        # PVS = all six. Cluster 0 (camera) has four portals; cluster 2 is first reached through portal 0 (a narrow hole), then
        # the wide route 0-3 -> 3-2 (portal 3, a second 0-2 route) is refused after the overrun. Its rectangle must be whole.
        self._run(3, r'''
    for (int c = 0; c < 6; c++) for (int k = 0; k < 3; k++) { cluster_lo[c][k] = 100; cluster_hi[c][k] = 100; }
    for (int k = 0; k < 3; k++) { cluster_lo[0][k] = -1; cluster_hi[0][k] = 1; }
    counts[1] = 6; counts[5] = 5; counts[6] = 20; pvs_count = 6;
    for (int c = 0; c < 6; c++) rows[c] = 0x3f;
    quad(0, 0.1f, 0.2f, -0.1f, 0.1f);  portals[0] = (bsp_portal){0, 2, 0, 4};
    quad(1, -1.f, 1.f, -1.f, 1.f);     portals[1] = (bsp_portal){0, 3, 4, 4};
    quad(2, -1.f, 1.f, -1.f, 1.f);     portals[2] = (bsp_portal){3, 4, 8, 4};
    quad(3, -1.f, 1.f, -1.f, 1.f);     portals[3] = (bsp_portal){0, 2, 12, 4};
    quad(4, -1.f, 1.f, -1.f, 1.f);     portals[4] = (bsp_portal){4, 5, 16, 4};
    uint16_t lists[][3] = {{0, 1, 3}, {0, 0, 0}, {0, 3, 0}, {1, 2, 0}, {2, 4, 0}, {4, 0, 0}};
    uint32_t n[6] = {3, 0, 2, 2, 2, 1}, k = 0;
    for (int c = 0; c < 6; c++) { portal_adj_start[c] = k; for (uint32_t i = 0; i < n[c]; i++) portal_adj_items[k++] = lists[c][i]; }
    portal_adj_start[6] = k;
    compute_visibility();
    assert(prof_portal_overruns == 1);
    assert(visible[2]);
    assert(cluster_rect[2][0] <= -0.99f && cluster_rect[2][1] <= -0.99f && cluster_rect[2][2] >= 0.99f && cluster_rect[2][3] >= 0.99f);
''')

    def test_a3_degenerate_portal_is_traversed_whole_screen(self):
        # A portal with fewer than three corners (no rectangle to project) used to be skipped: cluster 1 behind it was never seen.
        self._run(16, r'''
    for (int c = 0; c < 2; c++) for (int k = 0; k < 3; k++) { cluster_lo[c][k] = 100; cluster_hi[c][k] = 100; }
    for (int k = 0; k < 3; k++) { cluster_lo[0][k] = -1; cluster_hi[0][k] = 1; }
    counts[1] = 2; counts[5] = 1; counts[6] = 2; pvs_count = 2;
    rows[0] = rows[1] = 3;
    portals[0] = (bsp_portal){0, 1, 0, 2};   /* two corners only */
    portal_adj_start[0] = 0; portal_adj_start[1] = 1; portal_adj_start[2] = 2;
    portal_adj_items[0] = 0; portal_adj_items[1] = 0;
    compute_visibility();
    assert(visible[1]);
    assert(cluster_rect[1][0] <= -0.99f && cluster_rect[1][2] >= 0.99f);
''')


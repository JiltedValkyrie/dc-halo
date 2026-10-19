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
        cc = shutil.which(os.environ.get('CC', 'gcc'))
        if not cc:
            self.skipTest('host compiler unavailable')
        source = (ROOT / 'src/level.c').read_text()
        cluster = source[source.index('static int cluster_at(const float p[3]) {'):source.index('/* Screen rectangle')]
        compute = source[source.index('static void compute_visibility(void) {'):source.index('static int chunk_in_view')]
        portal = source[source.index('static int screen_rect('):source.index('static void compute_visibility(void) {')]
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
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
#define PORTAL_DEPTH 16
#define PORTAL_WALK_MAX 1024
typedef struct {int front,back; uint32_t first_vert,vert_count;} bsp_portal;
static bsp_portal portals[1]={{0,1,0,3}};
static float verts[9]={-.5f,-.5f,-2, .5f,-.5f,-2, 0,.5f,-2};
static const float *portal_verts=verts;
static float cluster_rect[256][4], focal=240, xsq=1, near_z=.01f;
/* Identity view: test input already in eye coordinates. */
typedef struct {float x,y,z;} shz_vec3_t;
static int view_mat;
static void shz_xmtrx_load_3x4(const int *m) {(void)m;}
static shz_vec3_t shz_vec3_init(float x,float y,float z) {return (shz_vec3_t){x,y,z};}
static shz_vec3_t shz_xmtrx_transform_point3(shz_vec3_t v) {return v;}
static float shz_invf_fsrra(float z) {return 1/z;}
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
    leaf=-1; compute_visibility(); assert(visible[0] && visible[1] && !portal_rects_on);
    leaf_clusters=0; compute_visibility(); assert(visible[0] && visible[1]);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'visibility.c'
            path.write_text(harness)
            exe = Path(tmp) / 'visibility.exe'
            subprocess.run([cc, '-std=c11', '-Wall', '-Wextra', str(path), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_object_clusters_flood_through_portals(self):
        """OpenCE structure_clusters_in_sphere: an object belongs to its own cluster and to every cluster its bounding sphere
        reaches through a portal polygon; a cluster box that merely overlaps the sphere (a room behind a wall) is not reached."""
        cc = shutil.which(os.environ.get('CC', 'gcc'))
        if not cc:
            self.skipTest('host compiler unavailable')
        source = (ROOT / 'src/level.c').read_text()
        body = source[source.index('static int sphere_meets_portal('):source.index('static void placement_visibility(')]
        harness = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef struct {float x,y,z;} shz_vec3_t;
static shz_vec3_t shz_vec3_init(float x,float y,float z) {return (shz_vec3_t){x,y,z};}
static shz_vec3_t shz_vec3_sub(shz_vec3_t a,shz_vec3_t b) {return (shz_vec3_t){a.x-b.x,a.y-b.y,a.z-b.z};}
static shz_vec3_t shz_vec3_scale(shz_vec3_t a,float s) {return (shz_vec3_t){a.x*s,a.y*s,a.z*s};}
static float shz_vec3_dot(shz_vec3_t a,shz_vec3_t b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
static float shz_vec3_magnitude_sqr(shz_vec3_t a) {return shz_vec3_dot(a,a);}
static shz_vec3_t shz_vec3_cross(shz_vec3_t a,shz_vec3_t b) {return (shz_vec3_t){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static shz_vec3_t shz_vec3_normalize_safe(shz_vec3_t a) {float m=sqrtf(shz_vec3_dot(a,a)); return m>0?shz_vec3_scale(a,1/m):a;}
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
            subprocess.run([cc, '-std=c11', '-Wall', '-Wextra', str(path), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

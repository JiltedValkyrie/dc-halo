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
static uint32_t vis_bits[8]; static uint64_t vis64;
static int portal_cull=1, portal_rects_on, portal_incomplete;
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

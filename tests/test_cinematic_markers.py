import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/assets'))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    from cinematic_markers import Markers, matrix, quaternion   # noqa: E402
else:
    Markers = None
    matrix = None
    quaternion = None


@unittest.skipUnless(INVADER, invader_defs.REASON)
class MarkerTests(unittest.TestCase):
    def test_rotation_roundtrip(self):
        for q in ([0, 0, 0, 1], [1, 0, 0, 0], [0, 1, 0, 0],
                  [0, 0, 1, 0], [.2, -.5, .7, .3]):
            m = matrix(q, [1, 2, 3])
            np.testing.assert_allclose(matrix(quaternion(m), m[:3, 3]), m, atol=1e-6)

    def test_owned_seat_and_cryo_markers(self):
        inventory = ROOT / 'assets_build/a10/campaign/inventory.json'
        if not inventory.exists():
            self.skipTest('owned assets unavailable')
        markers = Markers(json.loads(inventory.read_text()))
        self.assertEqual(markers.seat(261, ''), 'seat')
        seat = markers.attachment(261, 'seat', 258, '')
        np.testing.assert_allclose(seat[:3], [.50557756, 0, .15182544], atol=1e-6)
        cryo = markers.attachment(264, 'driver', 270, '')
        # Driver orientation rotates a seated root into the tube; a Z lift alone fails.
        self.assertGreater(abs(matrix(cryo[3:7], cryo[:3])[1, 2]), .99)
        self.assertEqual(cryo[7], 0)

    def test_marker_names_match_without_case(self):
        """#57: models.c:785 model_find_marker compares with _stricmp. The Pelican seat's camera marker name 'camera P-riderLM' is the model's 'camera p-riderlm':
        an exact compare fell to node 0 (the hull's root), and x50's seated Jenkins camera stood over the bay, the roof see-through."""
        class Tag:
            def __init__(self, node):
                self.node, self.path = node, 'pelican'
        model = Tag({'markers': [{'name': 'camera p-riderlm', 'instances': [{'node index': 3, 'rotation': [0, 0, 0, 1], 'translation': [1.0, 0.5, 0.25]}]}],
                     'regions': [{'permutations': [{'markers': [{'name': 'cd-passengerl01', 'node index': 2, 'rotation': [0, 0, 0, 1], 'translation': [0.0, 1.0, 0.0]}]}]}]})
        node, m = Markers.marker(None, model, 'camera P-riderLM')
        self.assertEqual(node, 3)
        np.testing.assert_allclose(m[:3, 3], [1.0, 0.5, 0.25])
        self.assertEqual(Markers.marker(None, model, 'CD-passengerL01')[0], 2)   # a region permutation's marker the same way
        self.assertEqual(Markers.marker(None, model, 'camera P-riderLB', absent_ok=True)[0], 0)   # absent: node 0 (objects.c:1979)
        with self.assertRaises(ValueError):
            Markers.marker(None, model, 'camera P-riderLB')

    def test_c10_x50_seated_camera_has_its_marker(self):
        """The baked x50 row: the seated FIRST_PERSON at 2053 names a node of the Pelican and a marker off its origin (before #57: node 0, marker 0 0 0)."""
        import struct
        path = ROOT / 'assets_build/c10/campaign/cinematics.bin'
        if not path.exists():
            self.skipTest('c10 not built')
        d = path.read_bytes()
        ns = struct.unpack_from('<6I', d, 0)[2]
        first, count = struct.unpack_from('<2I', d, 24)
        base = 24 + 16 * ns
        seated = []
        for k in range(first, first + count):
            tick, op = struct.unpack_from('<2I', d, base + 48 * k)
            v = struct.unpack_from('<8f', d, base + 48 * k + 16)
            if op == 35 and v[5] == 1.0:
                seated.append((tick, v))
        self.assertEqual([t for t, _ in seated], [2053])
        v = seated[0][1]
        self.assertGreaterEqual(v[4], 0)
        self.assertGreater(abs(v[1]) + abs(v[2]) + abs(v[3]), 0.1)   # the seat's camera marker, not the hull origin

    def test_actual_mount_resolves_parent_order_and_rejects_cycle(self):
        cc = shutil.which(os.environ.get('CC', 'gcc'))
        if not cc:
            self.skipTest('host gcc unavailable')
        source = (ROOT / 'src/level.c').read_text()
        functions = []
        for name in ('pose_placement_b', 'cinematic_mount'):   # cinematic_mount poses with pose_placement_b (the cutscene blend, f0412259); pose_placement_e only wraps it
            match = re.search(r'^static [^\n]*\b'+name+r'\([^\n]*\) \{.*?^\}', source, re.M | re.S)
            self.assertIsNotNone(match)
            functions.append(match.group())
        shift = re.search(r'^static float cine_world_base\[CINEMATIC_MAX_ACTORS\]\[3\];.*?^static void cine_world_shift\(.*?^\}', source, re.M | re.S)   # #288: cinematic_mount shifts a world relative parent
        self.assertIsNotNone(shift)
        functions.insert(0, shift.group())
        harness = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "anim.h"
#include "cinematic.h"
#define PROFILE_JOB(job, statement) do { statement; } while(0)
typedef struct { anim_set_t set; } graph_t;
typedef struct { uint32_t tag; uint8_t *data; uint32_t off[9]; uint16_t nodes; int16_t mouth_anim, emotion_anim;
    anim_set_t cinema_set; rig_t *cinema_rig,*rig; graph_t *graph; } model_t;
typedef struct { unsigned model; float pos[3],r[9],scale,mouth_aperture; animator_t anim; int cinema_anim; uint16_t emotion1; } placement_t;
typedef struct { int16_t prev; uint8_t kind, w6; float prev_t; } cine_blend_t;   /* level.c: the blend row pose_placement_b reads */
static void pose_placement_b(const model_t *m, const animator_t *a, int cinema_anim, float mouth_aperture, int emotion1, const cine_blend_t *bl, anim_mat_t skin[]);
static model_t models[1]; static placement_t placements[3];
static const cine_blend_t *cine_blend_of(const placement_t *pl) { (void)pl; return NULL; }   /* no blend row in this scene */
static unsigned static_placement_count, placement_count;
static int cinema_mode;   /* cine_world_shift: no world relative row in these scenes (mask clear) */
void cinematic_actor_pose(uint32_t object,const float p[3],float y,float t,float r) {
    (void)object;(void)p;(void)y;(void)t;(void)r;
}
'''
        cases = r'''
int main(void) {
    uint8_t data[44]={0}; int16_t parent=-1; float pos[3]={0,0,2},q[4]={0,0,0,1};
    memcpy(data,&parent,2);memcpy(data+8,pos,12);memcpy(data+20,q,16);
    models[0].data=data;models[0].nodes=1;
    cinematic_actor_t actors[2]={0};
    actors[0].object_index=2;actors[0].parent_object=1;
    actors[0].attachment[2]=3;actors[0].attachment[6]=1;
    actors[1].object_index=1;actors[1].parent_object=UINT32_MAX;
    cinematic_frame_t f={.actors=actors,.actor_count=2};
    for(int i=0;i<2;i++) {
        placements[i].scale=1;placements[i].anim.anim=-1;
        placements[i].r[0]=placements[i].r[4]=placements[i].r[8]=1;
    }
    placements[1].pos[0]=10;
    uint8_t state[CINEMATIC_MAX_ACTORS]={0};
    assert(cinematic_mount(&f,0,state)==0);
    assert(fabsf(placements[0].pos[0]-10)<1e-5f);
    assert(fabsf(placements[0].pos[2]-5)<1e-5f);
    actors[1].parent_object=2;memset(state,0,sizeof(state));
    assert(cinematic_mount(&f,0,state)==-1);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp)/'mount.c', Path(tmp)/'mount.exe'
            c.write_text(harness+'\n'.join(functions)+cases)
            subprocess.run([cc, '-std=c11', '-fasm', '-O2', '-Wall', '-Wextra', '-Werror',
                '-I'+str(ROOT/'src'), '-I'+str(ROOT/'third_party/SH4DER-PVR/third_party/sh4zam/include'), str(c),
                str(ROOT/'src/anim.c'), str(ROOT/'third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c'),
                '-lm', '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

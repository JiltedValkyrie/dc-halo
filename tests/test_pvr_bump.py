"""Exercise actual renderer UV-frame/light packing with synthetic triangles."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NativeBumpTests(unittest.TestCase):
    def test_uv_frame_and_moving_light(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text()
        body = re.search(r"^static int bump_setup\(.*?^\}", source, re.M | re.S).group()
        fixture = r'''
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <sh4zam/shz_vector.h>
#include <sh4zam/shz_trig.h>
typedef struct { float x,y,z,u,v; } bsp_vertex;
typedef struct { unsigned first_index,index_count,first_vertex,vertex_count; float lo[3],hi[3]; } bsp_chunk;
typedef struct { shz_vec3_t tangent,bitangent,normal; int state; } bump_basis_t;
static bump_basis_t *bump_basis;
static uint32_t counts[7]={0,0,1},bump_parameters;
static float cam[3]={0,0,1};
static int bsp_strips=1;
static bsp_chunk chunks[1]={{0,4,0,3,{0,0,0},{0,0,0}}};
static bsp_vertex vertices[3]={{0,0,0,0,0},{1,0,0,1,0},{0,1,0,0,1}};
static uint16_t indices[4]={3,0,1,2};
static void reset(void) { free(bump_basis); bump_basis=NULL; }
'''
        cases = r'''
int main(void) {
    assert(bump_setup(chunks));
    assert(fabsf(bump_basis[0].tangent.x-1)<0.001f);
    assert(fabsf(bump_basis[0].bitangent.y-1)<0.001f);
    assert(fabsf(bump_basis[0].normal.z-1)<0.001f);
    assert(((bump_parameters>>24)&255)+((bump_parameters>>16)&255)==255);
    assert((bump_parameters&65535)==0); /* head-on: no planar light, finite azimuth */
    uint32_t before=bump_parameters;
    cam[0]=1; assert(bump_setup(chunks)); assert(bump_parameters!=before);
    assert(((bump_parameters>>8)&255)>0);
    cam[0]=0;cam[1]=1; assert(bump_setup(chunks));
    assert((bump_parameters&255)>=62 && (bump_parameters&255)<=65);
    reset(); vertices[1].u=-1;
    assert(bump_setup(chunks));
    assert(fabsf(bump_basis[0].tangent.x+1)<0.001f);
    assert(fabsf(bump_basis[0].bitangent.y-1)<0.001f); /* mirrored U does not flip V */
    reset(); vertices[1].u=0;vertices[2].v=0;
    assert(!bump_setup(chunks)); /* collapsed UVs: skip, no NaNs */
    reset(); vertices[1].u=1;vertices[2].v=1;
    bsp_strips=0;chunks[0].index_count=3;indices[0]=0;indices[1]=1;indices[2]=2;
    assert(bump_setup(chunks)); /* triangle-list fallback */
    reset(); return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "bump.c", Path(tmp) / "bump.exe"
            c.write_text(fixture + body + cases)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

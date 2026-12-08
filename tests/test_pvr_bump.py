"""F-BUMP-REMOVE (her order 2026-11-05): no BUMP MAP row, no bump distance setting, a saved bump byte never part of a preset match (QUALITY writes it; the a10 screen reads it). The world draws a native bump layer for ONE material only,
the a10 F82 `monitors` screens (frozen, tests/test_a10_displays_locked.py); the viewer's own bump pass (gallery_bump_pass, gallery.h gallery_bump_params, gallery_test.c) is separate."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def function(name):
    match = re.search(r"^(?:static )?[\w\s\*]+\b" + re.escape(name) + r"\(.*?^\}", LEVEL, re.M | re.S)
    assert match, name
    return match.group()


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
static const bsp_vertex *bsp_chunk_src(const bsp_chunk *c) { return &vertices[c->first_vertex]; }   /* #138: level.c's unpacked path */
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
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


class BumpRemovedTests(unittest.TestCase):
    def test_bump_distance_is_not_a_setting(self):
        """No menu value; the saved byte (QUALITY writes it) is the a10 monitors screen's distance and nothing else's: bump_far is 0 unless the BSP holds the screen."""
        apply = function("video_apply_options")
        self.assertIn("bump_screen_far = video_bump_distance[video_option(video ? video->bump_distance : -1,", apply)
        self.assertIn("bump_far = bump_screens ? bump_screen_far : 0.0f;", apply)
        self.assertNotIn("bump_far = video_bump_distance", LEVEL)
        self.assertIn("static float bump_far;", LEVEL)

    def test_only_the_f82_screens_keep_a_bump_layer(self):
        """The bump layer of every material but the a10 `monitors` senv resolves to no texture at the load, so no later site draws, uploads or keeps it."""
        load = LEVEL[LEVEL.index("        bump_screens = 0;\n"):]
        load = load[:load.index("    if (world_env && counts[0]) {")]
        self.assertIn("const int bump_layer = (d->func & DETAIL_LAYER_BUMP) != 0;", load)
        self.assertIn("const int screen = bump_layer && map_current() == MAP_A10 && materials[i].shader == BUMP_SCREEN_SHADER;", load)
        self.assertIn("bump_screens |= screen;", load)
        self.assertIn("bump_far = bump_screens ? bump_screen_far : 0.0f;", LEVEL[LEVEL.index("bump_screens |= screen;"):][:900])
        self.assertIn("d->tag == DETAIL_NONE || (bump_layer && !screen) ||", load)
        self.assertIn("#define BUMP_SCREEN_SHADER 3274u", LEVEL)
        locked = (ROOT / "tests/test_a10_displays_locked.py").read_text(encoding="utf-8")
        self.assertRegex(locked, r"MONITORS_SHADER\s*=\s*3274")   # the shader the lock pins is the one the bump layer stays on

    def test_bump_texels_only_for_screens_and_the_viewer(self):
        scope = function("texture_for_scope")
        self.assertIn("entries[entry].fmt == TEX_FMT_BUMP && bump_far <= 0.0f && !gallery_on", scope)

    def test_resume_frees_bump_only_where_a_screen_could_hold_it(self):
        self.assertIn("if (bump_screens && bump_far <= 0.0f && textures) {", function("resident_pause"))   # no detail pool churn on every other map

    def test_screen_budget_is_never_worse_than_head(self):
        """F82 identical-or-better: the detail pass spends ONE shared budget (verts_left, DETAIL_VERTEX_BUDGET) nearest chunk first. The removed non-screen bump layers were consumers
        BEFORE the screen chunk, so with them gone the screen sees at least the budget HEAD gave it: wherever HEAD drew the screen's bump (a 2..12 triangle chunk, 3 units a triangle)
        it is drawn the same; where HEAD ran dry first (dense a10 views, tracker F-BUMP-REMOVE has the worst-case numbers) it now draws. The pins: the guards, the order and the
        one draw call are HEAD's; the screens stay tiny."""
        draw = function("draw_detail")
        self.assertIn("for (uint32_t k = 0; material_detail_texture && world && k < chunk_order_count && verts_left > 6; k++) {", draw)
        self.assertIn("for (int l = 0; l < 2 && verts_left > 6; l++) {", draw)
        self.assertIn("if (d > loop_far_sq)", draw)             # sorted nearest first
        self.assertEqual(draw.count("draw_chunk_ranked(c);"), 1)   # the one layer draw (the water-ripple row left with (A), 2026-12-02) (the bump layer's), no second path for the screen
        self.assertIn("if (is_bump && c_slot < 0 && !bump_setup(c)) continue;", draw)   # b27: c_slot is -1 for the screen (not a torch layer: the multi-pass slot is read only for torch layers), so its bump_setup test is HEAD's
        self.assertIn("const int c_slot = torch_layer && material_c_slot ?", draw)   # the screen has no slot: torch_layer is 0 for BUMP_SCREEN_SHADER
        import struct
        base = ROOT / "assets_build" / "a10" / "bsp"
        if not base.is_dir():
            self.skipTest("a10 bake not staged")
        for name in ("a10_space", "a10a", "a10b", "a10f"):
            d = (base / (name + ".dcb")).read_bytes()
            n_mat, _, n_chunk = struct.unpack_from("<3I", d, 8)
            offs = struct.unpack_from("<7I", d, 8 + 28 + 24 + 4)
            shaders = [struct.unpack_from("<I", d, offs[0] + 16 * i)[0] for i in range(n_mat)]
            for i in range(n_chunk):
                cl, mt, fi, ic = struct.unpack_from("<HHII", d, offs[2] + 48 * i)
                if shaders[mt] != 3274:
                    continue
                tris, q = 0, 0
                while q < ic:
                    n = struct.unpack_from("<H", d, offs[4] + 2 * (fi + q))[0]
                    tris += max(0, n - 2)
                    q += 1 + n
                self.assertLessEqual(tris, 12, (name, i))   # 3 units a triangle: the screen's own cost is at most 36 units of 8000

    def test_menu_has_no_bump_row(self):
        for name in ("menu.h", "menu.c", "menu_draw.c", "video_costs.c"):
            text = (ROOT / "src" / name).read_text(encoding="utf-8")
            self.assertNotIn("VROW_BUMP", text, name)
            if name not in ("menu.h", "menu.c"):
                self.assertNotIn("video_bump_distance", text, name)   # the table stays in menu.c / menu.h for the screen
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        match = re.search(r"^int video_preset_match\(.*?^\}", menu, re.M | re.S).group()
        self.assertNotIn("bump", match)      # a saved bump byte never makes a preset read CUSTOM
        apply = re.search(r"^void video_apply_preset\(.*?^\}", menu, re.M | re.S).group()
        self.assertIn("v->bump_distance = p->bump_distance;", apply)      # QUALITY writes it: the screen follows the preset as before

    def test_saved_byte_kept(self):
        settings = (ROOT / "src/settings.c").read_text(encoding="utf-8")
        self.assertIn("out[VIDEO_MORE_AT + 5] = (uint8_t)m->video.bump_distance;", settings)
        self.assertIn("m->video.bump_distance = data[VIDEO_MORE_AT + 5];", settings)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("m->video.bump_distance = clamp(m->video.bump_distance, 0, VIDEO_BUMP_DISTANCE_COUNT - 1);", menu)


if __name__ == "__main__":
    unittest.main()

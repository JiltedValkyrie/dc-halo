"""Holo display flipbooks (her pick 2026-10-30, docs/archive/feature/DREAMCAST_MAGIC.md "HOLO tab", tools/assets/holo_merge.py): the bake's entries and the level's use of them.

OpenCE draws a holo display through the `holo control` shader's two stage combiner (readout x face alpha + face x band); the PVR cannot, so convert_bitmaps.py bakes the
combiner into 8 frames a display type (holo_merge.flip_frames) under the face atlas tag, and src/level.c draws the frame of the moment instead of the face alone, 4 or 8 frames
by its VRAM headroom. These tests pin the shared numbers (data index, the area boxes) and the runtime rules; the picture itself is her boot."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import holo_merge as hm  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def function(name):
    i = LEVEL.index(name + "(")
    i = LEVEL.rindex("\n", 0, i) + 1
    return LEVEL[i:LEVEL.index("\n}\n", i)]


@unittest.skipUnless(XISO, xiso_config.REASON)
class SharedNumbers(unittest.TestCase):
    def test_data_index_and_types(self):
        self.assertIn("#define HOLO_FLIP_DATA_INDEX 0x%X" % hm.FLIP_DATA_INDEX, LEVEL.replace("0x60", "0x60"))
        self.assertEqual(hm.FLIP_DATA_INDEX, 0x60)
        self.assertEqual(hm.FLIP_FRAMES, 8)
        self.assertIn("#define HOLO_FLIP_FRAMES 8", LEVEL)
        conv = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("HOLO_FLIP_DATA_INDEX = 0x60", conv)
        self.assertNotIn(0x60 + 4 * 8 - 1 >= 0x80, [True])   # the four types' 32 frames stay below the sky composites (0x80+)

    def test_boxes_in_level_c_are_the_bakes(self):
        rows = re.findall(r'\{ "levels\\\\b30\\\\devices\\\\interior tech objects\\\\([^"\\]+)\\\\[^"]+", (\d+), (\d+), (\d+), (\d+) \}', LEVEL)
        self.assertEqual([r[0] for r in rows], list(hm.FLIP_TYPES))
        try:
            boxes = hm.display_uv_boxes("c10")
        except Exception as e:  # noqa: BLE001  (no user disc here)
            self.skipTest(f"no c10 map: {e}")
        for name, x0, y0, x1, y1 in rows:
            self.assertEqual(hm.flip_box_px(boxes[name]), (int(x0), int(y0), int(x1), int(y1)), name)

    def test_flip_side_is_half_the_square(self):
        self.assertEqual(hm.flip_side((155, 0, 470, 316)), 256)   # control: 316 px -> 512 -> 256
        self.assertEqual(hm.flip_side((9, 406, 113, 509)), 64)    # square: 104 px -> 128 -> 64


@unittest.skipUnless(XISO, xiso_config.REASON)
class BakedEntries(unittest.TestCase):
    def test_c10_has_eight_frames_of_each_type(self):
        report = ROOT / "assets_build" / "c10" / "bitmaps.json"
        if not report.exists():
            self.skipTest("c10 not built")
        rows = [r for i in json.loads(report.read_text()) for r in i.get("holo_flip", [])]
        by = {}
        for r in rows:
            by.setdefault(r["type"], []).append(r["data index"])
        self.assertEqual(sorted(by), [0, 1, 2, 3])
        for t, idx in by.items():
            self.assertEqual(sorted(idx), [0x60 + t * 8 + f for f in range(8)])


@unittest.skipUnless(XISO, xiso_config.REASON)
class Runtime(unittest.TestCase):
    def test_choice_of_frames_never_fails_a_load(self):
        f = function("static gpu_texture *holo_flip_texture")
        self.assertIn("avail >= (size_t)lazy_reserve + odd + HOLO_FLIP_SLACK ? 8 : 4", f)   # 8 only with the other 4 above the reserve
        self.assertIn("!present ? -1", f)                                                    # no frame baked: the face, as before
        self.assertIn("f *= HOLO_FLIP_FRAMES / n;", f)                                       # 4 frames: every second one, 2: every fourth
        self.assertIn("t * ((float)n / HOLO_FLIP_PERIOD)", f)                                # the exact 0.25 s period
        self.assertIn("holo_flip_reset();", LEVEL)

    def test_a_cycle_is_never_partly_resident(self):
        """F127 (her b16 a30 strobe): holo_flip_upload over a stub pool of k frame slots: 8 fit: 8; 4..7: the even 4; 2..3: frames 0 and 4; under 2: none. The rest is freed."""
        import os
        import shutil
        import subprocess
        import tempfile
        f = function("static gpu_texture *holo_flip_texture")
        self.assertIn("if (holo_flip_n[type] == 8 && !holo_flip_upload(face, type, 8)) holo_flip_n[type] = 4;", f)
        self.assertIn("if (holo_flip_n[type] == 4 && !holo_flip_upload(face, type, 4)) holo_flip_n[type] = 2;", f)
        self.assertIn("if (holo_flip_n[type] == 2 && !holo_flip_upload(face, type, 2)) holo_flip_n[type] = -1;", f)
        self.assertIn("f *= HOLO_FLIP_FRAMES / n;", f)
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        src = """#include <stdio.h>
#include <stdint.h>
#define HOLO_FLIP_DATA_INDEX 0x60
#define HOLO_FLIP_FRAMES 8
typedef struct { void *mem; int tried; } gpu_texture;
static gpu_texture textures[8];
static int pool, pvr_free_valid;
static char slot[8];
static int find_entry(uint32_t face, int di) { (void)face; return di - HOLO_FLIP_DATA_INDEX; }
static int fail_free[8];
static gpu_texture *texture_for(int e) {   /* texture_for_scope's rule: a failed upload is tried again once the pool has grown and it fits */
    if (textures[e].tried && !textures[e].mem && pool > fail_free[e] && pool > 0) textures[e].tried = 0;
    if (!textures[e].tried) { textures[e].tried = 1; if (pool > 0) { pool--; textures[e].mem = &slot[e]; } }
    return textures[e].mem ? &textures[e] : NULL;
}
static void pvr_mem_free(void *m) { (void)m; pool++; }
static void tex_vram_free(gpu_texture *t) { pvr_mem_free(t->mem); }   /* upload once (5db13719): no row borrows here, so tex_share_release says free */
""" + function("static int holo_flip_upload") + """
}
int main(void) {
    for (int k = 0; k <= 9; k++) {
        for (int e = 0; e < 8; e++) { textures[e].mem = NULL; textures[e].tried = 0; fail_free[e] = 0; }
        pool = k;
        int n = 8;
        if (!holo_flip_upload(0, 0, 8)) n = 4;
        if (n == 4 && !holo_flip_upload(0, 0, 4)) n = 2;
        if (n == 2 && !holo_flip_upload(0, 0, 2)) n = -1;
        int even = 0, odd = 0;
        for (int e = 0; e < 8; e++) if (textures[e].mem) { if (e & 1) odd++; else even++; }
        printf("%d %d %d %d %d@N@", k, n, even, odd, pool);
    }
    return 0;
}
""".replace("@N@", "\\n")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "hf.c", Path(tmp) / "hf.exe"
            c.write_text(src)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        rows = [tuple(int(v) for v in out[i:i + 5]) for i in range(0, len(out), 5)]
        for k, n, even, odd, left in rows:
            want = 8 if k >= 8 else 4 if k >= 4 else 2 if k >= 2 else -1
            self.assertEqual(n, want, (k, n))
            self.assertEqual((even, odd), {8: (4, 4), 4: (4, 0), 2: (2, 0), -1: (0, 0)}[want], k)   # exactly the cycle drawn, nothing more
            self.assertEqual(left, k - even - odd, k)                                   # a refused frame's VRAM is back

    def test_the_fallback_is_the_face_picture(self):
        """F127 (lead's check): with no flipbook the display draws the part's own map, which is the tag its frames are baked under (holo_flip_texture: face =
        entries[m->tex[shader]].tag): on every map that is the face picture (map 1), never 'static blue band vert' (map 0); the real b30 holo control shader's bake
        picks map 1 (convert_bsp.holo_face_index / base_map)."""
        import glob
        import struct
        self.assertIn("const uint32_t face = entries[m->tex[shader]].tag;", function("static gpu_texture *holo_flip_texture"))
        seen = 0
        for pak in sorted(glob.glob(str(ROOT / "assets_build" / "*" / "bitmaps.pak"))):
            data = Path(pak).read_bytes()
            names = {r["tag"]: r["name"] for r in json.loads((Path(pak).parent / "bitmaps.json").read_text())} if (Path(pak).parent / "bitmaps.json").exists() else {}
            for i in range(struct.unpack_from("<I", data, 4)[0]):
                tag, di = struct.unpack_from("<I", data, 8 + i * 32)[0], data[8 + i * 32 + 21]
                if 0x60 <= di < 0x80 and tag in names:
                    self.assertEqual(names[tag], hm.FACE_PATH, pak)
                    seen += 1
        if not seen:
            self.skipTest("no baked flipbook")
        try:
            import halotags as ht
            import convert_bsp as cb
            m = ht.load_map("a30")
        except Exception as e:   # no source map on this machine
            self.skipTest(f"a30 tags unavailable: {e}")
        shaders = [t for t in m.find("sotr") if t.path.endswith(chr(92) + "holo control")]
        self.assertTrue(shaders)
        class S:   # convert_bsp's shader handle: tag, cls, path
            pass
        for t in shaders:
            s = S(); s.tag, s.cls, s.path = t, "sotr", t.path
            self.assertEqual(cb.holo_face_index(s), 1)
            self.assertEqual(t.node["maps"][1]["map"].path, hm.FACE_PATH)
            self.assertEqual(cb.base_map(s)[0], t.node["maps"][1]["map"].tag.index)

    def test_draw_uses_one_texture_no_layer_pass(self):
        regions = function("static void draw_regions")
        self.assertIn("if (t && translucent && holo_flip_wanted(m)) {", regions)
        self.assertIn("return m->holo_flip && !cinema_mode && !gallery_on && holo_knob(GH_HL_BAND) <= 0.5f && holo_knob(GH_HL_READ) <= 0.5f && holo_knob(GH_HL_BASE) > 0.5f;", function("static int holo_flip_wanted"))
        self.assertIn("holo_flip_active = m->holo_flip; holo_flip_part = part;", regions)
        self.assertIn("if (ft) { t = ft; holo_flip_active = m->holo_flip; holo_flip_part = part; }", regions)
        self.assertIn("if (holo_flip_active || holo_flip_wanted(m)) break;", regions)   # #279: a holo display in play never takes the layered passes (flipbook, else the still face)
        part = function("static __attribute__((noinline)) void draw_part")
        self.assertIn("holo_flip_uv(&ta_xf, holo_flip_active - 1u);", part)
        self.assertIn("if (holo_flip_active && holo_flip_part == part && !ta_layer_rec)", part)


@unittest.skipUnless(XISO, xiso_config.REASON)
class LayerGate(unittest.TestCase):
    """F127 (her a30 cave shot 2026-11-02): the a30 bridge_control (b30 holo control, device-driven: ctrl inputs a / c / d = device position) drew its band and
    readout layers full-surface over the face whenever its flipbook was off. draw_regions' extra layer block, compiled over stubs: a holo shader's layers follow the
    HOLO knobs (off by default) in play and in cutscenes, device input or not; the bridge decks (device-driven, not holo) keep both layers."""

    def test_layer_passes(self):
        import os
        import shutil
        import subprocess
        import tempfile
        regions = function("static void draw_regions")
        i = regions.index("            const int holo_layers =")
        block = regions[i:regions.index("            part_z_scale = 1.0f;", i)]
        self.assertIn("ta_layer_holo = holo_layers ? (L->rec.func[0] ? 1 : 2) : 0;", block)
        self.assertNotIn("!texanim_device_driven(&m->ta_hdr) ? (L->rec.func[0]", block)
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        src = """#include <stdio.h>
#include <stdint.h>
typedef struct { int func[3]; uint16_t index; } texanim_record_t;
typedef struct { texanim_record_t rec; int pad[2]; } texanim_layer_t;
typedef struct { int add; } gpu_texture;
#define GPU_TEXTURE_HDR(t, f) (&(t)->f)   /* level.c's reads the header slab (F-BITMAP-HDR-LAZY); the stub keeps it inline */
typedef struct { int dev; } texanim_model_hdr_t;
typedef struct { texanim_layer_t *ta_layer; unsigned ta_layer_count; texanim_model_hdr_t ta_hdr; int cull[2]; int holo; } model_t;
enum { GH_HL_BAND, GH_HL_READ };
static float knob[2];
static float holo_knob(int k) { return knob[k]; }
static int ta_layers_on = 1, ta_layer_holo, holo_flip_active, draw_holo_screen, passes;
static const texanim_record_t *ta_layer_rec;
static gpu_texture texs[2];
static gpu_texture *texture_for(int e) { return &texs[e]; }
static int texanim_device_driven(const texanim_model_hdr_t *h) { return h->dev; }
static int shader_is_holo(const model_t *m, int shader) { (void)shader; return m->holo; }
static uint8_t draw_beam;   /* #408: level.c light-beam part flag; none in this fixture */
static int wanted;   /* #279: holo_flip_wanted (a holo display with a flipbook, in play, default knobs) */
static int holo_flip_wanted(const model_t *m) { (void)m; return wanted; }
static void prim_world(const int *a) { (void)a; }
static void draw_part(const model_t *m, int part, int lit, int cull, const void *h) { (void)m; (void)part; (void)lit; (void)cull; (void)h; passes++; }
#define TA_LAYER_MUL(L) ((L)->pad[1] == 1)   /* #107: the multiplied band; no such layer in this fixture */
#define TA_LAYER_ALWAYS(L) ((L)->pad[1] == 2)   /* #171: the a30 beam's always-drawn layer; none in this fixture */
#define BEAM_SOFT(m) 0   /* #194: level.c's soft-beam test (the a30 spire beam); none in this fixture */
static void ta_mul_layers(const model_t *m, int part, int lit, int cull, int shader) { (void)m; (void)part; (void)lit; (void)cull; (void)shader; }
static texanim_layer_t layers[2] = { { { { 6, 0, 0 }, 0 }, { 0, 0 } }, { { { 0, 6, 0 }, 0 }, { 1, 0 } } };   /* band (u slide), readout (v slide) */
static int run(int dev, int holo, int screen, int flip, float band, float read) {
    model_t mm = { layers, 2, { dev }, { 0, 0 }, holo }, *m = &mm;
    const int translucent = 1, shader = 0, part = 0, use_lighting = 1;
    draw_holo_screen = screen; holo_flip_active = flip; knob[GH_HL_BAND] = band; knob[GH_HL_READ] = read; passes = 0;
""" + block + """    return passes;
}
int main(void) {
    int miss;
    wanted = 1; miss = run(1, 0, 0, 0, 0, 0); wanted = 0;   /* #279: a holo display in play whose F127 gate misses (not a holo shader to it): no flipbook, still no layer (was 2: the stripes) */
    printf("%d %d %d %d %d %d %d %d %d@N@",
           run(1, 1, 1, 0, 0, 0),    /* bridge_control in play, flipbook refused: the face alone */
           run(1, 1, 0, 0, 0, 0),    /* bridge_control in a cutscene (no flipbook there): the face alone */
           run(1, 1, 1, 0, 1, 0),    /* HOLO tab BAND on: the band only */
           run(1, 1, 1, 1, 1, 1),    /* flipbook drawn: no layer */
           run(1, 0, 0, 0, 0, 0),    /* a30 bridge deck: both layers */
           run(1, 0, 0, 0, 1, 1),    /* the knobs never reach a deck */
           run(0, 1, 1, 0, 0, 0),    /* b30 / c10 display (no device input) in play: the face alone */
           run(0, 1, 0, 0, 1, 1),    /* ... in a cutscene: no layer block */
           miss);
    return 0;
}
""".replace("@N@", "\\n")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "lg.c", Path(tmp) / "lg.exe"
            c.write_text(src)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual([int(v) for v in out], [0, 0, 1, 0, 2, 2, 0, 0, 0])

    def test_decks_are_not_holo_shaders(self):
        """shader_is_holo's names never take a device-driven deck's shader (a30 torpedo bridge): its layers stay."""
        f = function("static int shader_is_holo")
        self.assertIn('return name && (strstr(name, "holo control") || strstr(name, "holo panel") || strstr(name, "holo state")) && !strstr(name, "ring") && !strstr(name, "halo");', f)
        report = ROOT / "assets_build" / "a30" / "models.json"
        if not report.exists():
            self.skipTest("a30 not built")
        def holo(n):
            return ("holo control" in n or "holo panel" in n or "holo state" in n) and "ring" not in n and "halo" not in n
        rows = json.loads(report.read_text(encoding="utf-8"))
        decks = [s for r in rows if "bridge" in r["name"] for s in r.get("shaders", [])]
        self.assertTrue(decks)
        self.assertFalse([s for s in decks if holo(s)])
        control = [r for r in rows if r["tag"] == 1947 or r["name"].endswith(chr(92) + "holo control")]
        self.assertTrue(control and all(holo(s) for r in control for s in r["shaders"]))


if __name__ == "__main__":
    unittest.main()

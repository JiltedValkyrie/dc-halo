"""F-FX-CARD-SQSEND: draw_fx's particles and emit_card's far cards go to the TA through KOSMOS Maths' store-queue sender (ksma_sqsend_hdr, _vtx / _vtx_oargb), one run per quad.
The host harness compiles the REAL helper text from level.c (world_header, fx_quad_send, card_quad_send) and compares its transfers with the pvr_prim code they replace on random
quads; a mutant must be caught. Wiring pins: both callers use the helpers, prim_world sends world_header's header, and the #278 DIRECT RENDER row is gone."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SOURCE = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))
FLAGS = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]
SW = [str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_complex_sw.c")]


def quads_text():
    return SOURCE[SOURCE.index("/* F-FX-CARD-SQSEND: a particle's"):SOURCE.index("/* F-FX-CARD-SQSEND end */")]


def slice_text():
    header = SOURCE[SOURCE.index("/* The header prim_world sends:"):SOURCE.index("/* Shader kind 5 (convert_bsp.base_map)")]   # world_header and prim_world
    return header + quads_text()


class Harness(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.exe = {}
        if not CC:
            return
        for name, text in (("same", slice_text()), ("mutant", slice_text().replace("k == 3 ? PVR_CMD_VERTEX_EOL", "k == 2 ? PVR_CMD_VERTEX_EOL", 1))):
            d = Path(cls.dir.name) / name
            d.mkdir()
            (d / "fx_card_slice.h").write_text(text)
            cls.exe[name] = d / "t.exe"
            subprocess.run([CC, *FLAGS, "-I" + str(d), str(ROOT / "tests/fx_card_sqsend_test.c"), *SW, "-lm", "-o", str(cls.exe[name])], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_the_stream_is_pvr_prims(self):
        run = subprocess.run([str(self.exe["same"])], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("cases 20000 transfers 73336 bad 0", run.stdout)   # 6,667 particles and 6,667 cards of 5 transfers, 6,666 prim_world headers
        self.assertIn("sequences 4000 two-volume 4000 bad 0", run.stdout)   # a WORLD SERIES receiver header, then a particle or card header: the same ta_mod2 after each

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_a_wrong_flag_is_caught(self):
        run = subprocess.run([str(self.exe["mutant"])], capture_output=True, text=True)
        self.assertNotEqual(run.returncode, 0, "the mutant must change the stream: " + run.stdout)


class Wiring(unittest.TestCase):
    def body(self, head):
        fn = SOURCE[SOURCE.index(head):]
        return fn[:fn.index("\n}\n")]

    def test_callers(self):
        fx = self.body("static void draw_fx(void) {")
        self.assertIn("fx_quad_send(hdr, vx, vy, co, si, inv, uv, argb);", fx)
        self.assertNotIn("pvr_prim(", fx)
        self.assertNotIn("pvr_dr_target", fx)
        card = self.body("static int emit_card(")
        self.assertIn("card_quad_send(hdr, q, uv, argb);", card)
        self.assertNotIn("pvr_prim(", card)
        self.assertNotIn("prim_fogged(", card)   # the fogged header goes inside the run (world_header)

    def test_runs_and_prim_world(self):
        quads = quads_text()
        self.assertEqual(quads.count("uint32_t sq = ksma_sqsend_begin();"), 2)
        self.assertEqual(quads.count("ksma_sqsend_end(sq);"), 2)
        self.assertEqual(quads.count("sq = ksma_sqsend_hdr(sq, "), 2)
        self.assertNotIn("pvr_prim(", quads)   # nothing KallistiOS sends inside a run
        self.assertIn("ksma_sqsend_end(sq);\n    ta_mod2 = 0;", quads)   # a particle header ends a two-volume run, as level_prim did
        self.assertIn("ksma_sqsend_end(sq);\n    ta_mod2 = mod2;", quads)   # a card leaves it as prim_world does
        self.assertIn("const pvr_poly_hdr_t *s = world_header(h, &f, &mod2);\n    pvr_prim((void *)s, sizeof(*s));\n    ta_mod2 = mod2;", SOURCE)   # level_prim zeroes ta_mod2 on the header: set after it

    def test_direct_render_row_retired(self):
        self.assertNotIn("fx_direct", SOURCE)
        self.assertNotIn("direct_fx", (ROOT / "src/menu.h").read_text(encoding="utf-8"))
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertNotIn("direct_fx", menu_c)
        self.assertNotIn("VROW_TOOL_DIRECT_FX }", menu_c)   # on no tab
        self.assertIn("case VROW_TOOL_DIRECT_FX: break;", menu_c)   # the step switch takes the retired id as a no-op
        self.assertEqual(menu_c.count("9 + XF_INFO_N, 11, 11, 10, 9, 6, PVR_FX_TAB_COUNTS 2 };"), 2)   # TOOLS: 10 rows in both campaign tables
        self.assertNotIn("DIRECT RENDER", (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))
        self.assertIn("VROW_TOOL_LOOK_DIAG, VROW_TOOL_DIRECT_FX, VROW_FLASH_CARVE_START", (ROOT / "src/menu.h").read_text(encoding="utf-8"))   # the id stays: no other id moves


if __name__ == "__main__":
    unittest.main()

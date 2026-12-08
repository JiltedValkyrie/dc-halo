"""#265 SUPER XFAR (her ruling 2026-11-13: "xxfar when they are <24px ... never appear above 24px"; DEPARTURE F-SUPER-XFAR): a character's third geometry
past the far mesh, from a models_x.pak row. The rule (model_tier.h) with a fake tiny models_x.pak, so it does not wait for the bake; the wiring in level.c.
Zero rows (no Flood row yet, or no models_x.pak) is today's look."""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
TIER = (ROOT / "src/model_tier.h").read_text(encoding="utf-8")


def fake_pak(path):
    """DCMT, 4 rows {tag, offset, size, base crc}: a grunt with a tiny DCMD, a stale elite, an empty jackal, a tree prop."""
    blob = b"DCMD" + bytes(28)
    rows = [(0x47, 0, len(blob), 0x1234), (0x45, 0, len(blob), 0x1111), (0x4A, 0, 0, 0x7777), (0x7EE, 0, len(blob), 0x2222)]
    base = 8 + 16 * len(rows)
    rows = [(t, base if s else 0, s, c) for t, _, s, c in rows]
    path.write_bytes(b"DCMT" + struct.pack("<I", len(rows)) + b"".join(struct.pack("<4I", *r) for r in rows) + blob)


def function(name):
    a = LEVEL.index(name)
    return LEVEL[a:LEVEL.index("\n}\n", a) + 3]


@unittest.skipUnless(CC, "host compiler unavailable")
class SuperXfarRule(unittest.TestCase):
    def test_rule_and_rows(self):
        with tempfile.TemporaryDirectory() as folder:
            exe, pak = Path(folder) / "sxfar.exe", Path(folder) / "models_x.pak"
            fake_pak(pak)
            subprocess.run([CC, "-std=c11", "-fasm", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/model_sxfar_test.c"), "-o", str(exe), "-lm"], check=True, capture_output=True)
            out = subprocess.run([str(exe), str(pak)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("model_sxfar: 0 failures", out.stdout)


class SuperXfarWiring(unittest.TestCase):
    def test_loader(self):
        body = function("static void sxfar_load_meshes(void) {")
        self.assertIn("if ((!campaign_mode && !firefight_mode) || cinema_mode || gallery_on || !models) {", body)   # gameplay only
        self.assertIn('if (models) printf("SXFAR: off (%s)\\n"', body)   # #332: a boot says why none was asked
        self.assertIn('printf("SXFAR rows %u loaded (%lu B RAM), %u stale, %u size, %u ram, %u nodes, %u no-row (pak %s), under %.0f px\\n"', body)   # #332: once a load, always
        self.assertNotIn("if (meshes ||", body)
        self.assertIn("if (!m->character || m->hero || m->chief || m->shared_mesh || m->xfar || !m->data) continue;", body)
        self.assertIn("model_sxfar_row(rows, head[1], m->tag, m->model_crc, sys_free_ram(), XFAR_RAM_MARGIN)", body)   # the prop XFAR RAM gate
        self.assertIn("x->nodes != m->nodes", body)   # posed with the base's skin
        self.assertNotIn("flood", body.lower())       # no Flood list: a Flood form takes its row once one is baked
        self.assertEqual(LEVEL.count("    sxfar_load_meshes();"), 2)   # campaign and OUTPOST / FIREFIGHT, after the prop XFAR load (same RAM row)

    def test_draw(self):
        self.assertIn("&& !m->character && far_scenery(pl)", function("static int xfar_on("))   # a character's m->xfar is never a prop XFAR
        self.assertIn("*floor_far_state & 1u, CHAR_FLOOR_HOLD)", LEVEL)   # the far head reads bit 0
        self.assertIn("*floor_far_state = (uint8_t)(lod_far | (*floor_far_state & SXFAR_STATE));", LEVEL)
        self.assertIn("const int on = mode == IMPOSTOR_DRAW_FAR && !cinema_mode && !pl->cinema_anim && !pl->movie_star", LEVEL)   # only over a far draw, gameplay
        self.assertIn("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR, translucent, pl_variant_key(pl));", LEVEL)
        self.assertIn("build_ctx(sx_dm, pl,", LEVEL)
        self.assertIn("pose_cull_setup(sx_dm, pl)", LEVEL)
        self.assertEqual(LEVEL.count("sxfar_mesh(&models[pl->model], q->placement, q->lod)"), 2)   # the detail and fog passes: the same mesh

    def test_rule_text(self):
        self.assertIn("#define MODEL_TIER_SXFAR_PIXELS 24.0f", TIER)
        self.assertIn("return z > (was_sxfar ? edge : edge + 2.0f * hold);", TIER)   # never above 24 px


if __name__ == "__main__":
    unittest.main()

"""F15.c team colours, Option B (Lead ruling 2026-11-03): tools/assets/mp_cc.py (the MP maps' models / bitmaps step patches; convert_models.py and
convert_bitmaps.py untouched), src/mp_colours.h (tests/mp_colours_test.c) and its level.c wiring (MP ELF only). OpenCE game/game_engine.c:7319-7346."""
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))   # verify_build_inputs
sys.path.insert(0, str(ROOT))   # `tests` is a namespace package of the repo root: the shard runner starts in tests/
from tests import test_mp_engine as tme  # noqa: E402  (the host compiler lookup only)

import build_map  # noqa: E402
import mp_cc  # noqa: E402
import mp_maps  # noqa: E402


class MpColoursHost(unittest.TestCase):
    def run_c(self, flags):
        if not tme.CC:
            self.skipTest("needs a host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([tme.CC, "-std=c11", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests" / "mp_colours_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("mp_colours: 0 failures", run.stdout)

    def test_rules_strict(self):
        self.run_c([])

    def test_rules_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


class MpColoursBake(unittest.TestCase):
    def test_steps(self):
        for name in mp_maps.MP_MAPS:
            t = build_map.steps(name)
            self.assertEqual(t["bitmaps"][0], "tools/assets/mp_bitmaps.py", name)
            self.assertEqual(t["models"][0], "tools/assets/mp_models.py", name)
        for name in build_map.BUILDABLE:
            t = build_map.steps(name)
            self.assertEqual(t["bitmaps"][0], "tools/assets/convert_bitmaps.py", name)
            self.assertEqual(t["models"][0], "tools/assets/convert_models.py", name)
        for tool in ("convert_models.py", "convert_bitmaps.py"):
            self.assertNotIn("mp_cc", (ROOT / "tools/assets" / tool).read_text(encoding="utf-8"), tool)
        self.assertIn("mp_cc.patch_models(convert_models)", (ROOT / "tools/assets/mp_models.py").read_text(encoding="utf-8"))
        import verify_build_inputs as vbi
        for tool in ("tools/assets/mp_cc.py", "tools/assets/mp_bitmaps.py"):
            self.assertNotIn(tool, vbi.GALLERY_SOURCES)

    def test_patch_models(self):
        calls = []

        def src(shader, model_path, models=("characters\\jackal\\jackal",)):
            calls.append(models)
            return 2 if model_path in models else None

        cm = types.SimpleNamespace(cc_vertex_source=src, CC_VERTEX_MODELS=("characters\\jackal\\jackal",),
                                   CC_BITMAP_MODELS=("characters\\elite\\elite", "characters\\cyborg\\cyborg"))
        undo = mp_cc.patch_models(cm)
        self.assertEqual(cm.cc_vertex_source(None, "characters\\cyborg\\cyborg"), 2)   # step 1 now (convert_models.py:868 calls it without `models`)
        self.assertEqual(cm.cc_vertex_source(None, "characters\\jackal\\jackal"), 2)
        self.assertIsNone(cm.cc_vertex_source(None, "characters\\cyborg\\cyborg", cm.CC_BITMAP_MODELS))   # out of step 2 (:869)
        self.assertEqual(cm.CC_BITMAP_MODELS, ("characters\\elite\\elite",))
        undo()
        self.assertIs(cm.cc_vertex_source, src)
        self.assertIn("characters\\cyborg\\cyborg", cm.CC_BITMAP_MODELS)

    def test_patch_models_real_module(self):
        import convert_models as cm
        before = (cm.cc_vertex_source, cm.CC_BITMAP_MODELS, cm.CC_VERTEX_MODELS)
        undo = mp_cc.patch_models(cm)
        self.assertNotIn("characters\\cyborg\\cyborg", cm.CC_BITMAP_MODELS)
        undo()
        self.assertEqual((cm.cc_vertex_source, cm.CC_BITMAP_MODELS, cm.CC_VERTEX_MODELS), before)
        self.assertIn("characters\\cyborg\\cyborg", cm.CC_BITMAP_MODELS)   # FIREFIGHT's Chief bots keep step 2 in the campaign tool

    def test_keep_fp_tint(self):
        paths = {153: "characters\\cyborg\\bitmaps\\cyborg", 160: "characters\\cyborg\\fp\\bitmaps\\cyborg hands fp"}
        table = {153: ("mask", (0.3, 0.4, 0.2)), 160: ("mask2", (0.3, 0.4, 0.2))}
        self.assertEqual(mp_cc.keep_fp_tint(table, paths.get), {160: ("mask2", (0.3, 0.4, 0.2))})
        cb = types.SimpleNamespace(tint_table=lambda m: dict(table))
        m = types.SimpleNamespace(tags={k: types.SimpleNamespace(path=v) for k, v in paths.items()})
        undo = mp_cc.patch_bitmaps(cb)
        self.assertEqual(set(cb.tint_table(m)), {160})
        undo()
        self.assertEqual(set(cb.tint_table(m)), {153, 160})


class MpColoursWiring(unittest.TestCase):
    def test_level_wiring(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")

        def mp_only(at):
            stack = []
            for line in lv[:lv.index(at)].split("\n"):
                if line.startswith("#if"):
                    stack.append(line.strip())
                elif line.startswith("#else") and stack:
                    stack[-1] = "#else of " + stack[-1]
                elif line.startswith("#endif") and stack:
                    stack.pop()
            self.assertIn("#if DCE_MULTIPLAYER", stack, at[:60])

        for at in ('#include "mp_colours.h"', "static uint8_t mp_colour_row[MP_MAX_PLAYERS];", "static int mp_cc_player(const model_t *m, const placement_t *pl) {",
                   "static int mp_cc_prepare(const model_t *m, const placement_t *pl) {", "if (mp_mode && mp_cc_prepare(m, pl)) return;",
                   "static void mp_level_colours(mp_run_t *r, int human_row) {", "        mp_level_colours(r, human_armour);\n"):
            mp_only(at)
        body = lv[lv.index("static void cc_colour_prepare(const model_t *m, const placement_t *pl) {"):]
        body = body[:body.index("\n}\n")]
        self.assertLess(body.index("if (mp_mode && mp_cc_prepare(m, pl)) return;"), body.index("if (pl->bot) {"))   # before FIREFIGHT's and the actor rows
        begin = lv.index("        mp_level_colours(r, human_armour);\n")
        self.assertLess(lv.rindex("r->bot[b].persona = mp_bot_persona_of(", 0, begin), begin)   # the personas are in
        self.assertIn("mp_change_colour(mp_live->game.v.teams, mp_live->game.p[p].team, mp_colour_row[p], rgb);", lv)


if __name__ == "__main__":
    unittest.main()

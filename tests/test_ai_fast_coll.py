"""F-AI-FAST-COLL: AI-only fast collision (ksma_bsp_descend_single + entry cache + probe prefix + stair-safe hybrid BSP-ray probe).
Behind DEBUG > AI > AI FAST COLL (default OFF, session only, unsaved, campaign + Firefight only; player and MP stay exact)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BSP = ROOT / "assets_build/a10/bsp"


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class AiFastCollPins(unittest.TestCase):
    def test_debug_row_is_ai_only_unsaved_and_off_in_mp(self):
        mh, mc, md, lv, st = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/level.c"), read("src/settings.c")
        self.assertIn("MENU_DBG_AI_FAST_COLL = 8388608u /* set = AI FAST COLL OFF", mh)
        self.assertIn("VROW_DEBUG_AI_FAST_COLL", mh)
        self.assertNotIn("AI_FAST_COLL", st)
        self.assertIn('*label = "AI FAST COLL";', md)
        self.assertIn('*note = "Faster enemy collision walk and probes. Not saved.";', md)
        self.assertIn("amove_set_fast_ai(!(menu_dev_image && (dbg_bits & MENU_DBG_AI_FAST_COLL)) && !mp_mode && !cinema_mode && !cinematic_on && (campaign_mode || firefight_mode));", lv)   # default ON (2026-12-05), bit = OFF
        self.assertIn('v->debug_bits & MENU_DBG_AI_FAST_COLL ? "OFF" : "ON"', md)
        self.assertIn("{ VROW_DEBUG_AI_FAST_COLL, MENU_DBG_AI_FAST_COLL }", mc)

    def test_entry_cache_cleared(self):
        """Parity 2026-12-05: the AI entry cache (bipmove_set_ai_fast's start node) never outlives its map or its body: a load (amove_load -> amove_unload -> amove_reset_all),
        a body reset, a respawn (id / variant / kind / position jump -> start_state) and a switch change all clear it"""
        am = read("src/actor_mover.c")
        unload = am[am.index("void amove_unload(void) {"):am.index("int amove_load(const char *dcm_path) {")]
        self.assertIn("amove_reset_all();", unload)
        self.assertIn("int amove_load(const char *dcm_path) {\n    amove_unload();", am)
        self.assertIn("for (unsigned i = 0; i < AMOVE_BODIES; i++) ai_entry[i].valid = 0;\n    hens_reset_all();", am)   # amove_reset_all
        self.assertIn("if (body < AMOVE_BODIES) { ai_entry[body].valid = 0; hens_bodies[body].valid = 0; }", am)   # amove_reset
        self.assertIn("start_state(b, k, pos);\n        ai_entry[body].valid = 0;", am)   # respawn / new body in the slot
        setf = am[am.index("void amove_set_fast_ai(int on) {"):am.index("int amove_fast_ai(void)")]
        self.assertIn("ai_entry[i].valid = 0;", setf)
        self.assertIn('printf("AI FAST COLL %s\\n", v ? "ON" : "OFF");', setf)   # the serial row, on a change only

    def test_player_never_calls_fast_ai(self):
        am = read("src/actor_mover.c")
        self.assertIn("static bipmove_entry_t ai_entry[AMOVE_BODIES];", am)
        self.assertIn("static int fast_ai_on;", am)
        player_fn = am[am.index("int amove_player_step_aim("):]
        self.assertNotIn("bipmove_set_ai_fast", player_fn)
        self.assertNotIn("coll_trace_fast_ai", player_fn)
        self.assertNotIn("hens_trace", player_fn)
        co = read("src/collision.c")
        ct_start = co.index("int coll_trace(")
        ct_end = co.index("int coll_trace_fast_ai(")
        ct_body = co[ct_start:ct_end]
        self.assertNotIn("trace_tree_fast", ct_body)
        self.assertNotIn("hull_fast", ct_body)
        self.assertNotIn("descend_seg_fast", ct_body)


class AiFastCollHarness(unittest.TestCase):
    def test_harness_on_a10a(self):
        compiler = shutil.which(os.environ.get("CC", "gcc"))
        if not compiler and os.name == "nt":
            cand = Path("C:/msys64/mingw64/bin/gcc.exe")
            if cand.exists():
                compiler = str(cand)
        if not compiler:
            self.skipTest("host C compiler missing")
        if not (BSP / "a10a.dcc").exists() or not (BSP / "a10a.dcm").exists():
            self.skipTest("built a10a collision assets missing")
        env = os.environ.copy()
        env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("ai_fast_coll_test" + (".exe" if os.name == "nt" else ""))
            subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include",
                            "-Dmemalign(a,n)=malloc(n)", "tests/ai_fast_coll_test.c", "src/actor_mover.c", "src/bipmove.c", "src/collision.c",
                            "-lm", "-o", str(exe)], cwd=ROOT, env=env, check=True)
            out = subprocess.run([str(exe), str(BSP / "a10a.dcc"), str(BSP / "a10a.dcm")], cwd=ROOT, env=env, capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("ai_fast_coll_test OK", out.stdout)


if __name__ == "__main__":
    unittest.main()

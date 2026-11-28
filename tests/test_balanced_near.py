"""OBJECT DETAIL BALANCED's near set (her request 2026-10-27): only the aimed hostile and the 2 nearest hostile characters draw their near
geometry in gameplay, the rest their far one. The pure rule in src/balanced_near.h (compiled and run on the host) and its wiring in
src/level.c draw_models; the player-facing text in the menu note, docs/GAME_GUIDE.md and docs/CONTROLS.md."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def draw_models_body():
    start = LEVEL.index("static void draw_models(")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class RuleTests(unittest.TestCase):
    def test_balanced_near_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "balanced_near_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests" / "balanced_near_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("balanced near ok", result.stdout)

    def test_constants(self):
        header = (ROOT / "src" / "balanced_near.h").read_text(encoding="utf-8")
        self.assertIn("#define BALANCED_NEAR_MAX 2u", header)
        self.assertIn("#define BALANCED_NEAR_HOLD_TICKS 15u", header)   # 0.5 s at 30 Hz
        self.assertIn("#define BALANCED_ALLY_NEAR_MAX 4u", header)     # F-ALLY-NEAR-SET: the allies' set (her order 2026-11-27)
        self.assertIn("models.c:1059-1064", header)                       # the OpenCE pick it departs from


class WiringTests(unittest.TestCase):
    def test_only_balanced_gameplay(self):
        self.assertIn('#include "balanced_near.h"', LEVEL)
        self.assertIn("static inline int balanced_rule_on(void) { return hero_tier == MODEL_TIER_BALANCED && !cinema_mode && !cinematic_on && !gallery_on && !(dbg_bits & MENU_DBG_BALANCED_OFF); }", LEVEL)

    def test_who_is_asked(self):
        # hostile living actors only (placement_enemy), never heroes, vehicles, bots, or a model whose far mesh is not lighter
        self.assertIn("if (!balanced_rule_on() || !m->far_lighter || m->hero || pl->vehicle || pl->bot) return 0;\n    if (placement_enemy(pl)) return !bal_near[pl->actor];", LEVEL)   # the Jackal and the Flood forms too (her ruling 2026-11-13)
        # F-ALLY-NEAR-SET: a living friend, campaign only, on foot (not a rider), outside the 4 nearest takes its far mesh; FIREFIGHT / OUTPOST / the cutscenes never
        self.assertIn("return balanced_ally(pl) && !bal_ally_near[pl->actor];", LEVEL)
        self.assertIn("static inline int balanced_ally(const placement_t *pl) { return campaign_mode && !firefight_mode && !pl->seated && placement_ally(pl); }", LEVEL)
        self.assertIn("bal_eligible[a] = depth > -1.0f;", LEVEL)
        self.assertIn("(void)bal_pick(bal_friend, -1, bal_ally_held, bal_ally_near, BALANCED_ALLY_NEAR_MAX);", LEVEL)
        self.assertIn("(void)bal_pick(bal_hostile, aimed, bal_held, bal_near, BALANCED_NEAR_MAX);", LEVEL)
        self.assertIn("memset(bal_friend, 0, sizeof(bal_friend));", LEVEL)
        self.assertIn("m->far_lighter = m->character && model_far_lighter(m);", LEVEL)
        self.assertIn("aim_has && aim_cur.actor >= 0 && aim_cur.actor < GP_MAX_ACTORS ? aim_cur.actor : -1", LEVEL)

    def test_draw_models_hook(self):
        body = draw_models_body()
        note = body.index("if (!translucent) balanced_note(m, pl, dist2);")
        frame = body.index("if (!translucent) balanced_near_frame();")
        self.assertLess(note, frame)
        self.assertLess(frame, body.index("qsort(placement_order, n, sizeof(chunk_key_t), chunk_key_cmp);"))
        hook = body.index("if (mode == IMPOSTOR_DRAW_NEAR && !aim_pin && (int)placement_order[k].i != near_ally && balanced_far(m, pl))")   # F-ALLY-NEAR-SET: #429's nearest ally inside the line is never far   # 7bb38dae (#458): the aimed enemy is pinned NEAR, so the balanced far rule skips it
        self.assertLess(body.index("placement_lod_mode(&lod_in)"), hook)          # after the editor's per-instance detail
        self.assertLess(hook, body.index("impostor_camera_inside(pl->r"))
        self.assertLess(hook, body.index("if (counted_char) {"))                  # the CHARS row counts it as far
        self.assertLess(hook, body.index("placement_drew[placement_order[k].i] = mode == IMPOSTOR_DRAW_NEAR"))   # the translucent pass follows

    def test_tracker_row(self):
        tracker = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("| F-ALLY-NEAR-SET |", tracker)   # DEPARTURE row, her order 2026-11-27

    def test_serial_row(self):
        self.assertIn('printf("BALANCED NEAR %u of %u hostile characters\\n", near, all);', LEVEL)


class PlayerTextTests(unittest.TestCase):
    def test_menu_and_docs_agree(self):
        phrase = "Only 2 enemies at once get sharp models"
        guide = (ROOT / "docs" / "GAME_GUIDE.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs" / "CONTROLS.md").read_text(encoding="utf-8")
        menu = "".join((ROOT / "src" / name).read_text(encoding="utf-8", errors="replace") for name in ("menu.c", "menu_draw.c"))
        for text in (guide, controls):
            self.assertIn(phrase.lower(), text.replace("\n", " ").lower())
        self.assertIn("not just the aimed and nearest ones", menu)   # pass 2 short note (Gouache / Scholar 11-03); the guide keeps the long phrase


if __name__ == "__main__":
    unittest.main()

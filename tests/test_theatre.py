"""F-THEATRE slice 1: DEBUG > TOOLS > PLAY SCENE plays any baked scene alone. The scene path must never reach a save; the row is dev images only."""
import json
import os
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
MENU = (ROOT / "src/menu.c").read_text(encoding="utf-8", errors="replace")
HEAD = (ROOT / "src/theatre.h").read_text(encoding="utf-8")
ROWS = [(int(m), int(s), n) for m, s, n in re.findall(r'\{ (\d), (\d), "([^"]+)" \}', MENU[MENU.index("theatre_scenes[THEATRE_SCENES] = {"):MENU.index("const recording_t recordings")])]
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SAVES = ("save_write", "save_vmu_write", "save_checkpoint", "autosave_", "level_view(", "campaign_step(", "level_save_for_quit")


def between(start, end):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index(end, i)]


class Theatre(unittest.TestCase):
    def test_every_scene_once(self):
        self.assertEqual(len(ROWS), 29)
        self.assertEqual(len({r[:2] for r in ROWS}), 29)
        self.assertEqual(sum(1 for r in ROWS if r[0] == 9), 5)
        pick = int(re.search(r"THEATRE_FIRST_PICK (\d+)", HEAD).group(1))
        self.assertEqual(ROWS[pick][2], "D40 X70")

    def test_table_against_the_bake(self):
        """Run with THEATRE_ASSETS=<assets_build> when the tree has no bake."""
        base = Path(os.environ.get("THEATRE_ASSETS", ROOT / "assets_build"))
        checked = 0
        for m, s, name in ROWS:
            report = base / MAPS[m] / "campaign" / "cinematics_report.json"
            if report.is_file():
                baked = json.loads(report.read_text(encoding="utf-8"))["scenes"][s]["name"]
                self.assertEqual(name, (MAPS[m] + " " + baked.replace("_", " ")).upper())
                checked += 1
        if not checked:
            self.skipTest("no cinematics_report")

    def test_the_scene_path_reaches_no_save(self):
        scene = between("static int play_campaign_scene(", "\n}\n")
        alone = between("if(theatre_scene>=0) {", "        goto done;\n    }\n")
        entry = between("int level_theatre(", "\n}\n")
        for body in (scene, alone, entry):
            for word in SAVES:
                self.assertNotIn(word, body)
        self.assertEqual(alone.count("play_campaign_scene("), 1)   # one pick, one scene: A10 X20 carries its handover once, no second play
        self.assertIn("campaign_free(&campaign);campaign_valid=checkpoint_valid=0;", alone)   # no game for a pause page, no abandon save after it
        cine = (ROOT / "src/cinematic.c").read_text(encoding="utf-8", errors="replace")
        for word in ("save_", "autosave", "checkpoint"):
            self.assertNotIn(word, cine)

    def test_the_skip_prompt_follows_the_skip_rule(self):
        self.assertIn('if(scene_skip_prompt && !(scene_skip_lock>=0.0f && frame && frame->elapsed>=scene_skip_lock)) hud_text(500,15,"START SKIP"', LEVEL)
        self.assertIn("scene_skip_prompt=(uint8_t)skippable;", between("static int play_campaign_scene(", "\n}\n"))

    def test_the_request_never_outlives_a_load(self):
        self.assertIn("done:\n    theatre_scene=-1;", LEVEL)

    def test_dev_image_only_and_no_game_dropped(self):
        row = MENU[MENU.index("case VROW_TOOL_THEATRE:   /* F-THEATRE"):]   # the activation row (an earlier `case VROW_TOOL_THEATRE: return 1;` is the row helper)
        self.assertIn("if (!menu_dev_image || m->campaign_active) return MENU_SILENT;", row[:400])


if __name__ == "__main__":
    unittest.main()

"""#321: the editor's Detail preview "Automatic (the game's rules)" and the ONE profile-wide Character LOD distance (profile key `character_lod_distance`).
The rule (charlod.py = src/placement_lod.h AUTO), the profile key (bound, default, upgrade, validator), the State setter (undo, unsaved), the viewstats numbers, the wiring."""
import re
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))

from tools.mapeditor import charlod as CL  # noqa: E402
from tools.mapeditor import state as S  # noqa: E402
from tools.mapeditor import viewstats as VS  # noqa: E402
import test_mapeditor_state as TS  # noqa: E402

cp = S.cp


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def ent(x=0.0, kind="biped", model="characters\\marine\\marine", full=False, shown="model", lod=None, tag=1):
    m = np.eye(4)
    m[0, 3] = x
    return SimpleNamespace(position=np.array([x, 0.0, 0.0]), kind=kind, model_name=model, full_detail=full, shown_as=shown, lod=lod, model_tag=tag, draw_lod=0, key=("e", x),
                           source="placement", scale=1.0, matrix=lambda: m)


EYE = np.zeros(3)


class Rule(unittest.TestCase):
    def test_a_character_is_low_only_past_the_distance(self):
        self.assertEqual(CL.lod_for(ent(11.9), EYE, 12.0, False), 0)
        self.assertEqual(CL.lod_for(ent(12.1), EYE, 12.0, False), 1)
        self.assertEqual(CL.lod_for(ent(30.0), EYE, 40.0, False), 0)               # a longer distance keeps it high
        self.assertEqual(CL.lod_for(ent(30.0), EYE, 25.0, False), 1)

    def test_hero_movie_star_card_and_non_characters_stay_as_they_are(self):
        self.assertEqual(CL.lod_for(ent(50.0, full=True), EYE, 12.0, True), 0)           # a hero model / a movie star in a cinematic (Entity.full_detail)
        self.assertEqual(CL.lod_for(ent(50.0, shown="card"), EYE, 12.0, True), 0)
        self.assertEqual(CL.lod_for(ent(50.0, kind="vehicle", model="vehicles\\warthog\\warthog"), EYE, 12.0, True), 0)
        self.assertEqual(CL.lod_for(ent(50.0, model="scenery\\rock"), EYE, 12.0, True), 0)
        self.assertEqual(CL.lod_for(ent(50.0, tag=None), EYE, 12.0, True), 0)             # nothing to lower

    def test_the_triangle_line_lowers_a_near_character_too(self):
        self.assertEqual(CL.lod_for(ent(2.0), EYE, 12.0, True), 1)
        self.assertEqual(CL.lod_for(ent(2.0, full=True), EYE, 12.0, True), 0)

    def test_a_card_is_never_changed_even_when_asked_low(self):
        self.assertEqual(CL.lod_for(ent(50.0, shown="card", lod="low"), EYE, 12.0, True), 0)

    def test_the_instance_choice_wins(self):
        self.assertEqual(CL.lod_for(ent(50.0, lod="high"), EYE, 12.0, True), 0)
        self.assertEqual(CL.lod_for(ent(1.0, lod="low"), EYE, 12.0, False), 1)
        self.assertEqual(CL.lod_for(ent(1.0, lod="low", full=True), EYE, 12.0, False), 0)  # a hero stays high even when asked low, as in the game

    def test_the_default_is_the_game_constant(self):
        src = read("src/level.c") if (ROOT / "src" / "level.c").exists() else None
        if src is None:
            self.skipTest("src/level.c not in this tree")
        self.assertEqual(float(re.search(r"#define ACTOR_LOW_DISTANCE ([0-9.]+)f", src).group(1)), CL.DEFAULT_DISTANCE)
        self.assertEqual(int(re.search(r"#define ACTOR_TRIS_ON (\d+)", src).group(1)), CL.TRIS_ON)
        self.assertEqual(CL.DEFAULT_DISTANCE, S.ACTOR_LOW_DISTANCE)


class Profile(unittest.TestCase):
    def test_absent_zero_and_empty_mean_the_default(self):
        for none in (None, 0, 0.0, "", False):
            self.assertIsNone(cp.normalize_character_lod_distance(none), none)

    def test_the_bound_is_4_to_255_and_rounds_to_a_tenth(self):
        self.assertEqual(cp.normalize_character_lod_distance(4), 4.0)
        self.assertEqual(cp.normalize_character_lod_distance(255), 255.0)
        self.assertEqual(cp.normalize_character_lod_distance(12.04), 12.0)
        self.assertEqual(cp.normalize_character_lod_distance(12.26), 12.3)
        for bad in (3.9, 255.1, -5, float("nan"), "12", True, [12]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                cp.normalize_character_lod_distance(bad)

    def test_upgrade_drops_zero_and_keeps_a_value(self):
        self.assertNotIn("character_lod_distance", cp.upgrade_profile({"schema": 3, "actors": [], "placements": [], "spawns": [], "character_lod_distance": 0}))
        self.assertEqual(cp.upgrade_profile({"schema": 3, "actors": [], "placements": [], "spawns": [], "character_lod_distance": 20})["character_lod_distance"], 20)

    def test_the_validator_names_a_set_value_and_a_bad_one(self):
        p = cp.default_profile()
        p["character_lod_distance"] = 20.0
        self.assertIn("character_lod_set", [i.code for i in cp.check_profile(p, None)] if False else [i.code for i in self.check(p)])
        p["character_lod_distance"] = 2.0
        self.assertIn(("character_lod_invalid", cp.ERROR), [(i.code, i.severity) for i in self.check(p)])

    def check(self, p):
        try:
            return cp.check_profile(p)
        except TypeError:
            return cp.check_profile(p, {})


class StateSetter(TS.StateCase):
    def setUp(self):
        super().setUp()
        self.cut()

    def test_the_default_then_a_value_then_back(self):
        s = self.state
        self.assertEqual(s.character_lod_distance(), 12.0)
        self.assertTrue(s.set_character_lod_distance(20))
        self.assertEqual(s.character_lod_distance(), 20.0)
        self.assertEqual(s.profile["character_lod_distance"], 20.0)
        self.assertFalse(s.set_character_lod_distance(20))                               # nothing changed: no undo step
        self.assertTrue(s.set_character_lod_distance(None))
        self.assertNotIn("character_lod_distance", s.profile)
        self.assertFalse(s.set_character_lod_distance(0))

    def test_a_bad_value_raises_and_changes_nothing(self):
        s = self.state
        with self.assertRaises(ValueError):
            s.set_character_lod_distance(300)
        self.assertEqual(s.character_lod_distance(), 12.0)

    def test_it_is_one_undo_step_and_unsaved_work(self):
        s = self.state
        before = S.profile_content(s.profile)
        s.set_character_lod_distance(30)
        self.assertNotEqual(S.profile_content(s.profile), before)                          # the Save chip turns orange
        self.assertFalse(s.saved_for_build)
        s.undo()
        self.assertEqual(s.character_lod_distance(), 12.0)
        s.redo()
        self.assertEqual(s.character_lod_distance(), 30.0)

    def test_a_loaded_bad_value_reads_as_the_default(self):
        s = self.state
        s.profile["character_lod_distance"] = "far"
        self.assertEqual(s.character_lod_distance(), 12.0)


class Numbers(unittest.TestCase):
    def test_the_characters_line_and_the_saving(self):
        box = dict(bounds_min=np.zeros(3), bounds_max=np.ones(3))
        near, far = SimpleNamespace(triangle_count=1000, positions=[0] * 600, **box), SimpleNamespace(triangle_count=250, positions=[0] * 150, **box)
        model_of = lambda e, lod: far if lod else near  # noqa: E731
        low = ent(30.0)
        low.key = ("a",)
        high = ent(3.0)
        planes = np.array([[0, 0, 0, 1.0]] * 6)                                             # everything inside
        out = {}
        draw = lambda e: CL.lod_for(e, EYE, 12.0, False)  # noqa: E731
        VS.model_stats(planes, [low, high, ent(40.0, kind="scenery", model="scenery\\rock")], model_of, draw, out)
        self.assertEqual((out["chars"], out["low"], out["saved"]), (2, 1, 750))
        s = VS.ViewStats(chars=2, chars_low=1, tris_saved=750)
        self.assertEqual(s.lines()[4], "Characters 2  low 1  saves 750 tris (est.)")


class Wiring(unittest.TestCase):
    def test_default_mode_menu_and_dialog(self):
        renderer, app = read("tools/mapeditor/render/renderer.py"), read("tools/mapeditor/app.py")
        self.assertIn('"detail": "auto"', renderer)
        self.assertIn("charlod.lod_for(e, eye, distance, over_line)", renderer)
        self.assertIn('("auto", "Automatic (the game\'s rules)"), ("chosen", "As chosen per thing")', app)
        self.assertIn("Character LOD distance...", app)
        self.assertIn("Reset character LOD distance", app)
        self.assertIn("def edit_character_lod(self):", app)
        self.assertIn("charlod.WU_METERS", app)
        self.assertIn('"Lights", "Low", "~ms"', app)

    def test_the_overlay_highlights_the_cost_line_after_the_characters_line(self):
        self.assertIn("heavy and i in (1, 5)", read("tools/mapeditor/render/overlay.py"))

    def test_no_qt_or_gl_in_the_rule(self):
        text = read("tools/mapeditor/charlod.py")
        self.assertNotIn("PySide6", text)
        self.assertNotIn("OpenGL", text)


if __name__ == "__main__":
    unittest.main()

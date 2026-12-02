"""#318 step C: the editor's per-actor "Dynamic lights: Automatic / Off" (profile key `dynamic_lights`, baked by build_cinematics as OP_LIGHTS, Cortana's p1b). No default by name: every
actor starts Automatic; she picks the characters, alone or as a multi-selection. Profile helpers, the State setter (keep, mixed, skip, undo, reset), the combo wiring."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))

from tools.mapeditor import state as S  # noqa: E402
import test_mapeditor_state as TS  # noqa: E402

cp = S.cp


class Profile(unittest.TestCase):
    def test_the_value_is_automatic_or_off_and_nothing_else(self):
        for none in (None, "", "auto", "Auto", "automatic", "Automatic", " AUTOMATIC "):
            self.assertIsNone(cp.normalize_dynamic_lights(none), none)
        for off in ("off", "Off", " OFF ", False):
            self.assertEqual(cp.normalize_dynamic_lights(off), "off", off)
        for bad in ("on", "yes", 1, True, "lit"):
            with self.assertRaises(ValueError, msg=bad):
                cp.normalize_dynamic_lights(bad)

    def test_an_actor_row_carries_off_and_drops_automatic(self):
        p = cp.default_profile()
        cp.set_actor_override(p, "x10", 3, "cap", None, None, None, dynamic_lights="off")
        self.assertEqual(cp.actor_override(p, "x10", 3), {"scene": "x10", "object_index": 3, "object_name": "cap", "dynamic_lights": "off"})
        cp.set_actor_override(p, "x10", 3, "cap", None, None, None, dynamic_lights="automatic")
        self.assertEqual(p["actors"], [])                                              # Automatic with nothing else: no row (the source)
        cp.set_actor_override(p, "x10", 3, "cap", None, None, "card", dynamic_lights="off", hero="on")
        row = cp.actor_override(p, "x10", 3)
        self.assertEqual((row["representation"], row["hero"], row["dynamic_lights"]), ("card", "on", "off"))     # beside the other fields

    def test_a_saved_profile_with_automatic_loads_clean_and_the_validator_names_a_bad_value(self):
        up = cp.upgrade_profile({"schema": 3, "actors": [{"scene": "x10", "object_index": 1, "hero": "on", "dynamic_lights": "Automatic"}], "placements": [], "spawns": []})
        self.assertNotIn("dynamic_lights", up["actors"][0])
        issues = []
        self.assertIsNone(cp._check_dynamic_lights({"dynamic_lights": "auto"}, "cs:x10:1", issues))
        self.assertEqual(cp._check_dynamic_lights({"dynamic_lights": "off"}, "cs:x10:1", issues), "off")
        self.assertEqual(issues, [])
        self.assertIs(cp._check_dynamic_lights({"dynamic_lights": "on"}, "cs:x10:1", issues), False)
        self.assertEqual([(i.severity, i.code) for i in issues], [(cp.ERROR, "dynamic_lights_unknown")])

    def test_the_bake_reads_what_the_editor_writes(self):
        # Cortana's build_cinematics.dynlight_off(row): the value is "off" (case folded, stripped); this is the string the editor stores
        row = {}
        p = cp.default_profile()
        cp.set_actor_override(p, "x10", 3, "cap", None, None, None, dynamic_lights="Off")
        row = cp.actor_override(p, "x10", 3)
        self.assertEqual(str(row.get("dynamic_lights", "")).strip().lower(), "off")
        self.assertEqual(row["dynamic_lights"], "off")                                  # stored lower case


class StateSetter(TS.StateCase):
    def setUp(self):
        super().setUp()
        self.cut()

    def row(self, i, scene="x10"):
        return cp.actor_override(self.state.profile, scene, i)

    def test_every_actor_starts_automatic(self):
        s = self.state
        for i in range(7):
            self.assertIsNone(s.lookup(self.key(i)).lights, i)                          # no default by name: the Chief and Cortana are lit like everyone
        self.assertEqual(s.profile["actors"], [])
        f = s.shared_fields([self.key(0), self.key(1)]).lights
        self.assertTrue(f.visible and f.enabled)
        self.assertIsNone(f.value)

    def test_one_actor_off_and_back(self):
        s = self.state
        r = s.set_dynamic_lights([self.key(3)], "off")
        self.assertEqual(r.changed, [self.key(3)])
        self.assertEqual(self.row(3)["dynamic_lights"], "off")
        self.assertEqual(s.lookup(self.key(3)).lights, "off")
        self.assertIsNone(s.lookup(self.key(0)).lights)
        self.assertEqual(s.set_dynamic_lights([self.key(3)], "off").skipped[0][1], "already off")
        s.set_dynamic_lights([self.key(3)], None)                                       # the reset
        self.assertEqual(s.profile["actors"], [])

    def test_a_multi_selection_sets_several_and_shows_mixed(self):
        s = self.state
        keys = [self.key(0), self.key(1), self.key(3)]
        self.assertEqual(sorted(s.set_dynamic_lights(keys, "off").changed), sorted(keys))
        self.assertEqual(s.shared_fields(keys).lights.value, "off")
        s.set_dynamic_lights([self.key(1)], None)
        self.assertIs(s.shared_fields(keys).lights.value, S.MIXED)                      # the combo shows nothing picked when they disagree
        self.assertEqual([self.row(i).get("dynamic_lights") for i in (0, 1, 3)], ["off", None, "off"])

    def test_the_other_fields_of_the_row_are_kept_both_ways(self):
        s = self.state
        s.set_hero([self.key(3)], "on")
        s.set_dynamic_lights([self.key(3)], "off")
        self.assertEqual((self.row(3)["hero"], self.row(3)["dynamic_lights"]), ("on", "off"))
        s.set_hero([self.key(3)], "off")                                                  # a hero edit keeps the lights choice
        self.assertEqual(self.row(3)["dynamic_lights"], "off")
        s.set_offset([self.key(3)], 1.0)
        self.assertEqual(self.row(3)["dynamic_lights"], "off")

    def test_undo_redo_and_unsaved(self):
        s = self.state
        before = S.profile_content(s.profile)
        s.set_dynamic_lights([self.key(3)], "off")
        self.assertNotEqual(S.profile_content(s.profile), before)                          # it is an edit like any other: the Save chip turns orange
        self.assertFalse(s.saved_for_build)
        s.undo()
        self.assertEqual(s.profile["actors"], [])
        s.redo()
        self.assertEqual(self.row(3)["dynamic_lights"], "off")

    def test_placements_and_models_without_one_are_skipped_with_a_reason(self):
        s = self.state
        s.set_scene("level:a10b")
        key = next(k for k in s._order if k.startswith("pl:"))
        r = s.set_dynamic_lights([key], "off")
        self.assertEqual(r.changed, [])
        self.assertIn("the LIGHTING option", r.skipped[0][1])                                  # gameplay lighting has its own option
        f = s.shared_fields([key]).lights
        self.assertTrue(f.visible and not f.enabled)
        self.assertIn("the LIGHTING option", f.reason)


class Wiring(unittest.TestCase):
    def test_the_combo_and_its_signal(self):
        app = (ROOT / "tools/mapeditor/app.py").read_text(encoding="utf-8", errors="replace")
        for text in ('lightsChanged = Signal(object)', 'self.lights.setObjectName("dynamic_lights")', 'S.LIGHTS_PLAIN[None]', "d.lightsChanged.connect(self.slot_arg(lambda lights: self._report(self.state.set_dynamic_lights(self.state.selection, lights))))",
                     "keeps the room's glow only. Uses less CPU."):
            self.assertIn(text, app)
        st = (ROOT / "tools/mapeditor/state.py").read_text(encoding="utf-8", errors="replace")
        self.assertIn('LIGHTS_IDS = {"auto": None, "off": "off"}', st)
        self.assertNotIn("Chief", st[st.index("LIGHTS_NOTE"):st.index("LIGHTS_NOTE") + 400])         # no hardcoded characters: she picks them


if __name__ == "__main__":
    unittest.main()

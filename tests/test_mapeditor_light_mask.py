"""Map editor: 'This light affects' (#299, her ask 2026-11-11; Halo: DCE DEPARTURE, editor opt-in, default OFF). A placement that owns a light can keep it off one kind of thing; the profile row
`light_mask` lists what the light leaves OUT (tools/assets/cutscene_profiles.py), the bake writes it into the light's flags, the game filters per object (tests/test_light_mask_299.py).

Every state here saves into a temp folder (the fake catalog's own project dir): her working profile is never touched."""
import json
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))
import test_mapeditor_state as TS  # noqa: E402
from tools.mapeditor import catalog as CAT  # noqa: E402
from tools.mapeditor import state as S  # noqa: E402
import cutscene_profiles as cp  # noqa: E402

ALL = list(cp.LIGHT_CLASSES)


class LightMask(TS.StateCase):
    def setUp(self):
        super().setUp()
        self.cut("level:a10b")

    def test_default_everything_is_ticked_and_nothing_is_saved(self):
        f = self.state.shared_fields(["pl:scenery:1"])
        self.assertTrue(f.lightmask.visible and f.lightmask.enabled)
        self.assertEqual(f.lightmask.value, {c: True for c in ALL})
        self.assertIn("lightmask", f.visible_controls)
        self.assertEqual(self.state.lookup("pl:scenery:1").light_mask, ())
        self.assertFalse(self.state._row("pl:scenery:1"))

    def test_unticking_a_class_writes_the_row_and_one_undo_step(self):
        s = self.state
        r = s.set_light_mask(["pl:scenery:1"], [c for c in ALL if c != "level"])
        self.assertEqual(r.changed, ["pl:scenery:1"])
        self.assertEqual(s._row("pl:scenery:1")["light_mask"], ["level"])
        self.assertEqual(s.lookup("pl:scenery:1").light_mask, ("level",))
        self.assertEqual(s.shared_fields(["pl:scenery:1"]).lightmask.value["level"], False)
        self.assertEqual(s.shared_fields(["pl:scenery:1"]).lightmask.value["characters"], True)
        s.undo()
        self.assertFalse(s._row("pl:scenery:1"))
        self.assertEqual(s.lookup("pl:scenery:1").light_mask, ())

    def test_everything_ticked_again_removes_the_row(self):
        s = self.state
        s.set_light_mask(["pl:scenery:1"], ["characters", "vehicles", "scenery"])
        self.assertEqual(s._row("pl:scenery:1")["light_mask"], ["pickups", "level"])
        r = s.set_light_mask(["pl:scenery:1"], ALL)
        self.assertEqual(r.changed, ["pl:scenery:1"])
        self.assertFalse(s._row("pl:scenery:1"))                         # Default everywhere: no row (nothing else was set on it)

    def test_other_overrides_on_the_row_survive_a_mask_edit(self):
        s = self.state
        s.set_draw_off(["pl:scenery:1"], True)
        s.set_light_mask(["pl:scenery:1"], ["characters"])
        row = s._row("pl:scenery:1")
        self.assertTrue(row["draw_off"])
        self.assertEqual(row["light_mask"], ["vehicles", "scenery", "pickups", "level"])
        s.set_light_mask(["pl:scenery:1"], ALL)
        self.assertTrue(s._row("pl:scenery:1")["draw_off"])               # only the mask went
        self.assertNotIn("light_mask", s._row("pl:scenery:1"))

    def test_all_unticked_is_refused_with_the_reason(self):
        r = self.state.set_light_mask(["pl:scenery:1"], [])
        self.assertEqual(r.changed, [])
        self.assertIn("removed placement", r.skipped[0][1])
        self.assertFalse(self.state._row("pl:scenery:1"))
        with self.assertRaises(ValueError):
            self.state.set_light_mask(["pl:scenery:1"], ["ghosts"])

    def test_the_same_choice_again_is_no_edit(self):
        s = self.state
        s.set_light_mask(["pl:scenery:1"], ["characters"])
        depth = len(s._undo)
        r = s.set_light_mask(["pl:scenery:1"], ["characters"])
        self.assertEqual((r.changed, r.skipped), ([], [("pl:scenery:1", "already so")]))
        self.assertEqual(len(s._undo), depth)

    def test_a_mixed_selection_shows_mixed_and_a_set_applies_to_all(self):
        s = self.state
        s.set_light_mask(["pl:scenery:1"], [c for c in ALL if c != "vehicles"])
        f = s.shared_fields(["pl:scenery:1", "pl:scenery:0"]).lightmask
        self.assertIs(f.value["vehicles"], S.MIXED)
        self.assertIs(f.value["level"], True)
        r = s.set_light_mask(["pl:scenery:1", "pl:scenery:0"], [c for c in ALL if c != "level"])
        self.assertEqual(sorted(r.changed), ["pl:scenery:0", "pl:scenery:1"])
        self.assertEqual(s._row("pl:scenery:0")["light_mask"], ["level"])
        self.assertEqual(s._row("pl:scenery:1")["light_mask"], ["level"])

    def test_what_cannot_own_a_light_is_skipped_with_a_reason(self):
        s = self.state
        self.assertFalse(s.shared_fields(["pl:biped:0"]).lightmask.visible)
        r = s.set_light_mask(["pl:biped:0"], ["characters"])
        self.assertEqual(r.changed, [])
        self.assertEqual(dict(r.skipped)["pl:biped:0"], S.NOT_IN_CAMPAIGN_TEXT)
        self.cut("cutscene:x10")
        actor = next(e.key for e in s.entities() if e.source == "cutscene")
        self.assertIn("placed light", dict(s.set_light_mask([actor], ["characters"]).skipped)[actor])
        self.assertFalse(s.shared_fields([actor]).lightmask.visible)

    def test_only_placements_that_own_a_light_once_the_bake_says_which(self):
        s = self.state
        s.catalog.light_owners = lambda: {"scenery:1"}
        self.assertTrue(s.shared_fields(["pl:scenery:1"]).lightmask.enabled)
        self.assertFalse(s.shared_fields(["pl:scenery:0"]).lightmask.visible)
        r = s.set_light_mask(["pl:scenery:1", "pl:scenery:0"], ["characters"])
        self.assertEqual(r.changed, ["pl:scenery:1"])
        self.assertIn("owns no light", dict(r.skipped)["pl:scenery:0"])
        s.catalog.light_owners = lambda: None                              # an unbaked map: every light-kind placement may be set
        self.assertTrue(s.shared_fields(["pl:scenery:0"]).lightmask.visible)

    def test_the_row_validates_and_the_bake_gets_the_bits(self):
        s = self.state
        s.set_light_mask(["pl:scenery:1"], ["characters", "scenery"])
        row = s._row("pl:scenery:1")
        self.assertEqual(cp.light_mask_bits(row["light_mask"]), 2 | 8 | 16)   # vehicles, pickups, level left out
        issues = cp.validate_profile(s.profile, ctx=s.ctx)
        self.assertEqual([i for i in issues if i.severity == cp.ERROR], [])
        self.assertIn("light_mask_set", {i.code for i in issues})


class OwnersFromTheBake(unittest.TestCase):
    """Catalog.light_owners reads assets_build/<map>/lights.json (the bake's report): every placement id of every BSP's dynamic lights; None without the file."""

    def make(self, assets):
        return SimpleNamespace(paths=SimpleNamespace(file=lambda rel: assets / rel), _lock=threading.RLock(), __dict__={})

    def call(self, assets):
        cat = CAT.Catalog.__new__(CAT.Catalog)
        cat._lock = threading.RLock()
        cat.paths = SimpleNamespace(file=lambda rel: assets / rel)
        return CAT.Catalog.light_owners(cat)

    def test_reads_every_bsp_and_none_without_the_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            assets = Path(tmp)
            self.assertIsNone(self.call(assets))
            (assets / "lights.json").write_text(json.dumps({"map": "a10", "bsps": {"a10a": {"lights": [{"placement": "machine:228"}, {"placement": "scenery:3"}]},
                                                                                     "a10b": {"lights": [{"placement": "machine:228"}, {"placement": "control:2"}]}}}), encoding="utf-8")
            self.assertEqual(self.call(assets), {"machine:228", "scenery:3", "control:2"})

    def test_a_file_in_the_old_shape_means_unknown(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "lights.json").write_text(json.dumps({"lights": []}), encoding="utf-8")
            self.assertIsNone(self.call(Path(tmp)))


class Wiring(unittest.TestCase):
    def test_the_window_has_five_boxes_and_a_signal(self):
        app = (ROOT / "tools" / "mapeditor" / "app.py").read_text(encoding="utf-8")
        for text in ('lightMaskChanged = Signal(object)', 'self.lightmask_title = make_label("This light affects", "dim")', "for cls, label in S.LIGHT_MASK_LABELS.items():",
                     "self.state.set_light_mask(self.state.selection, ticked)", "f.lightmask.visible"):
            self.assertIn(text, app)
        self.assertEqual(list(S.LIGHT_MASK_LABELS), list(cp.LIGHT_CLASSES))

    def test_the_note_says_it_needs_a_rebake(self):
        self.assertIn("lights rebake", S.LIGHT_MASK_NOTE)


try:
    import test_mapeditor_ui as UI
    HAVE_UI = UI.HAVE_QT
except Exception:   # noqa: BLE001 - no Qt in this environment: the window tests skip
    UI, HAVE_UI = None, False


@unittest.skipUnless(HAVE_UI, "needs PySide6")
class Window(UI.WindowCase if HAVE_UI else unittest.TestCase):
    """The inspector: five boxes under 'This light affects', visible for a placement that can own a light; a click is one edit and the boxes follow the state."""

    def open(self):
        w = self.fake_window()
        w._switch_scene("level:a10b")
        w.state.set_selection(["pl:scenery:1"])
        UI.pump(10)
        return w

    def boxes(self, w):
        return w.details.lightmask_boxes if hasattr(w, "details") else w.inspector.lightmask_boxes

    def test_boxes_follow_the_selection_and_a_click_is_one_edit(self):
        w = self.open()
        boxes = self.boxes(w)
        self.assertEqual(list(boxes), list(cp.LIGHT_CLASSES))
        self.assertTrue(all(b.isVisibleTo(w) for b in boxes.values()))
        self.assertTrue(all(b.isChecked() for b in boxes.values()))
        boxes["vehicles"].click()
        UI.pump(10)
        self.assertEqual(w.state._row("pl:scenery:1")["light_mask"], ["vehicles"])
        self.assertFalse(boxes["vehicles"].isChecked())
        self.assertTrue(boxes["level"].isChecked())
        w.a_undo.trigger()
        UI.pump(10)
        self.assertTrue(boxes["vehicles"].isChecked())
        self.assertFalse(w.state._row("pl:scenery:1"))

    def test_a_mixed_selection_shows_a_half_tick_and_one_click_changes_only_its_class(self):
        w = self.open()
        w.state.set_light_mask(["pl:scenery:1"], [c for c in cp.LIGHT_CLASSES if c != "vehicles"])
        w.state.set_selection(["pl:scenery:1", "pl:scenery:0"])
        UI.pump(10)
        boxes = self.boxes(w)
        self.assertEqual(boxes["vehicles"].checkState(), UI.Qt.PartiallyChecked)
        boxes["level"].click()
        UI.pump(10)
        for key in ("pl:scenery:1", "pl:scenery:0"):
            self.assertEqual(w.state._row(key)["light_mask"], ["level"])        # the half-ticked class counts as ticked, only 'level' changed

    def test_hidden_for_a_cutscene_actor(self):
        w = self.open()
        w._switch_scene("cutscene:x10")
        w.state.set_selection([w.state.entities()[0].key])
        UI.pump(10)
        self.assertFalse(any(b.isVisibleTo(w) for b in self.boxes(w).values()))


if __name__ == "__main__":
    unittest.main()

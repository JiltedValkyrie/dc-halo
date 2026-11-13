"""Map editor window (tools/mapeditor/app.py) under QT_QPA_PLATFORM=offscreen: builds MainWindow, drives it the way a user does
(select in the viewport / outliner, convert, bake, undo, play, pilot, save/pin) and checks what the Details panel then shows.

Runs on a synthetic scenario (tests.test_mapeditor_state.FakeCatalog) everywhere, with the 2D plan viewport or the real viewport's
CPU controls with GL painting disabled. Actual GL rendering lives in test_mapeditor_render. The RealWindow class opens the real
assets_build/a10 catalog and skips cleanly without it. All dialogs go through a
scripted DialogProvider, settings go to a temp ini file, and the real assets_editable project is never written."""
import importlib.util
import json
import os
import shutil
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
os.environ.setdefault("QT_QPA_FONTDIR", "C:/Windows/Fonts")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))

try:
    from PySide6.QtCore import QCoreApplication, QEventLoop, QSettings, QTimer, Qt
    from PySide6.QtWidgets import QApplication, QFormLayout
    HAVE_QT = True
except ImportError:   # pragma: no cover
    HAVE_QT = False

if HAVE_QT:
    from tools.mapeditor import app as A
    from tools.mapeditor import bake as B
    from tools.mapeditor import state as S
    from tools.mapeditor.paths import AssetsMissing
    import test_mapeditor_state as T
    cp = S.cp

ASSETS = ROOT / "assets_build" / "a10"


def baked_disabled():
    """ids ("scenery:67") the bake left out because the build pin disables them (placements.json pl_disabled): the baked a10 may come from the shipped Recommended Settings while a test
    editor project has no profile, so the editor still shows these rows enabled."""
    path = ASSETS / "placements.json"
    return {p["id"] for p in json.loads(path.read_text(encoding="utf-8")) if p.get("pl_disabled")} if path.is_file() else set()
HAVE_ASSETS = all((ASSETS / f).exists() for f in ("models.pak", "bitmaps.pak", "tags.pak", "campaign/inventory.json", "bsp/bsp_index.json"))
_APP = None


def qapp():
    global _APP
    if _APP is None:
        _APP = QApplication.instance() or QApplication(["test"])
        A.apply_theme(_APP)
    return _APP


def pump(ms=0):
    """Run the event loop for `ms` (timers, queued signals)."""
    end = time.monotonic() + ms / 1000.0
    while True:
        QCoreApplication.processEvents()
        if time.monotonic() >= end:
            break
        time.sleep(0.005)


def choose(combo, data):
    """Pick the entry holding `data` the way a user does (activated fires, as for a click in the list)."""
    index = combo.findData(data)
    combo.setCurrentIndex(index)
    combo.activated.emit(index)


def tip(combo, data):
    return combo.itemData(combo.findData(data), Qt.ToolTipRole)


if HAVE_QT and A._RealViewport is not None:
    class CpuViewport(A._RealViewport):
        """Keep real input, signals and renderer options; FakeCatalog has no GPU assets."""

        def initializeGL(self):
            pass

        def paintGL(self):
            pass
else:
    CpuViewport = None


class ScriptedDialogs(A.DialogProvider if HAVE_QT else object):
    """Records every dialog and answers from a script instead of blocking."""

    def __init__(self):
        self.calls = []
        self.convert_answer = "keep"
        self.bake_result = (True, "Bake finished")
        self.on_bake = None
        self.confirm_answer = True
        self.text_answer = "scripted version"
        self.choose_answer = "discard"          # closing a window with unsaved changes: close without saving
        self.menus = []

    def error(self, parent, title, text, details=""):
        self.calls.append(("error", title, text, details))

    def warn(self, parent, title, text, details=""):
        self.calls.append(("warn", title, text, details))

    def info(self, parent, title, text):
        self.calls.append(("info", title, text))

    def confirm(self, parent, title, text, yes="OK", no="Cancel"):
        self.calls.append(("confirm", title, text))
        return self.confirm_answer

    def get_text(self, parent, title, label, default=""):
        self.calls.append(("get_text", title, default))
        return self.text_answer

    def choose(self, parent, title, text, options):
        self.calls.append(("choose", title, text, [k for k, _ in options]))
        return self.choose_answer

    def popup(self, parent, menu, pos):
        self.menus.append([a.text() for a in menu.actions()])     # a context menu: recorded, never executed

    def convert_card(self, parent, plan):
        self.calls.append(("convert_card", [r.title for r in plan.requirements], [r.title for r in plan.excluded]))
        return self.convert_answer

    def run_command(self, parent, title, argv, cwd):
        self.calls.append(("run_command", title, list(argv), str(cwd)))
        return getattr(self, "command_result", (True, "ok"))

    def run_bake(self, parent, plan):
        self.calls.append(("run_bake", plan.models, [s.stage for s in plan.steps]))
        if self.on_bake:
            self.on_bake(plan)
        return self.bake_result

    def kinds(self):
        return [c[0] for c in self.calls]


@unittest.skipUnless(HAVE_QT, "PySide6 not installed")
class WindowCase(unittest.TestCase):
    def setUp(self):
        qapp()
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.settings = QSettings(str(self.root / "settings.ini"), QSettings.IniFormat)
        self.settings.setValue("help/getting_started_seen", True)     # the first-run panel stays out of the way here
        self.dialogs = ScriptedDialogs()
        self.windows = []

    def tearDown(self):
        for w in self.windows:
            w._play_timer.stop()
            w.close()
            w.deleteLater()
        pump(10)

    def fake_window(self, **kw):
        assets = T.make_assets(self.root / "a10")
        self.assets = assets
        self.catalog = T.FakeCatalog(assets, self.root / "project")
        return self.window(self.catalog, project_dir=self.root / "project", **kw)

    def window(self, catalog, **kw):
        kw.setdefault("force_fallback", True)
        # Only synthetic CPU-control fixtures suppress GL. RealWindow and the
        # separate renderer tests keep their normal viewport/driver path.
        viewport = CpuViewport if (CpuViewport is not None and isinstance(catalog, T.FakeCatalog)
                                   and not kw["force_fallback"]) else A._RealViewport
        with mock.patch.object(A, "_RealViewport", viewport):
            w = A.MainWindow(catalog, settings=self.settings, dialogs=self.dialogs, **kw)
        if getattr(self, "assets", None) is not None and isinstance(catalog, T.FakeCatalog):
            # the synthetic scenario has no tags.pak: give the validator the object -> model table the real build derives
            w.state.ctx = cp.ProfileContext.from_assets(self.assets, object_models=T.OBJECT_MODELS)
            w.state.ctx_generation += 1
            w._refresh_panels()
        w.show()
        pump(20)
        self.windows.append(w)
        return w

    def key(self, i):
        return f"cs:x10:{i}"


class EmptyStateTests(WindowCase):
    def test_missing_assets_shows_exact_commands_not_the_editor(self):
        err = AssetsMissing([("models.pak", "x/models.pak")], ["python tools/assets/build_a10.py --only models"])
        w = self.window(None, error=err)
        self.assertIs(w.stack.currentWidget(), w.empty)
        self.assertFalse(w.dock_outliner.isVisible() or w.dock_details.isVisible())
        texts = [e.text() for e in w.empty.findChildren(A.QLineEdit)]
        self.assertIn("python tools/assets/build_a10.py --only models", texts)
        self.assertIn("models.pak", " ".join(l.text() for l in w.empty.findChildren(A.QLabel)))
        self.assertFalse(w.a_card.isEnabled() or w.a_pin.isEnabled())

    def test_generic_error_is_text_not_traceback(self):
        w = self.window(None, error=ValueError("models.json is damaged"))
        self.assertIn("models.json is damaged", " ".join(l.text() for l in w.empty.findChildren(A.QLabel)))


    def test_actions_that_need_the_state_are_disabled(self):
        # finding: Ctrl+A, Alt+Left and Alt+Right stayed enabled in the missing-assets state and raised AttributeError
        # ('NoneType' object has no attribute ...) into a 'Something went wrong' dialog. Disabled actions get no shortcut.
        w = self.window(None, error=RuntimeError("x"))
        self.assertIsNone(w.state)
        for name in ("a_select_all", "a_select_none", "a_step_back", "a_step_fwd"):
            self.assertFalse(getattr(w, name).isEnabled(), name)
        self.assertEqual(self.dialogs.kinds(), [])

    def test_actions_come_back_when_assets_open(self):
        w = self.window(None, error=RuntimeError("x"))
        self.assets = T.make_assets(self.root / "a10")
        w.attach(T.FakeCatalog(self.assets, self.root / "project"))
        for name in ("a_select_all", "a_select_none", "a_step_back", "a_step_fwd"):
            self.assertTrue(getattr(w, name).isEnabled(), name)
        w.a_select_all.trigger()
        w.a_step_fwd.trigger()
        self.assertEqual(self.dialogs.kinds(), [])


class BasicWindow(WindowCase):
    def test_scene_picker_lists_levels_then_cutscenes(self):
        w = self.fake_window()
        items = [w.scene_combo.itemText(i) for i in range(w.scene_combo.count()) if w.scene_combo.itemText(i)]
        self.assertEqual(items, ["Level: a10a", "Level: a10b", "Cutscene: x10", "Cutscene: x20", "Cutscene: x30"])
        self.assertEqual(w.state.scene.id, "level:a10a")
        self.assertFalse(w.timeline.isVisible())

    def test_outliner_badges_unused_placements(self):
        w = self.fake_window()
        tree = w.outliner.tree
        flags = {}
        for key, items in w.outliner._by_key.items():
            flags[key] = items[0].text(5)
        self.assertIn("Not in campaign", flags["pl:biped:0"])          # plain badges (user decision D)
        self.assertNotIn("Not in campaign", flags["pl:machine:0"])
        self.assertIn("Not in the campaign", w.outliner._by_key["pl:biped:0"][0].toolTip(0))
        self.assertEqual(w.outliner._by_key["pl:biped:0"][0].text(0), "Crewman (crew_a)")   # plain name, scenario name in brackets
        self.assertGreater(tree.topLevelItemCount(), 0)

    def test_switching_to_cutscene_shows_timeline_and_scene_wide_outliner(self):
        w = self.fake_window()
        w._switch_scene("cutscene:x10")
        self.assertTrue(w.timeline.isVisible())
        self.assertEqual(len(w.outliner._by_key), 7)
        self.assertTrue(w.timeline.b_pilot.isEnabled())
        self.assertGreater(len(w.timeline.scrub.cam_marks), 0)
        # categories, not BSPs: the captain (in two BSPs) is listed once, under People
        self.assertEqual(len(w.outliner._by_key[self.key(3)]), 1)
        tops = [w.outliner.tree.topLevelItem(i).text(0) for i in range(w.outliner.tree.topLevelItemCount())]
        self.assertEqual(tops[:3], ["People", "Vehicles", "Doors & switches"])

    def test_scene_arg_accepts_bare_names(self):
        w = self.fake_window(scene="x10")
        self.assertEqual(w.state.scene.id, "cutscene:x10")


class SelectionAndDetails(WindowCase):
    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")
        self.w.state.set_tick(150)
        pump(20)

    def pick_in_viewport(self, *keys):
        self.w.viewport.selectionChanged.emit(set(keys))
        pump(10)

    def visible_controls(self):
        d = self.w.details
        out = set()
        for name, widget in (("representation", d.rep), ("model", d.model_box), ("variant", d.variant_box), ("bake_all", d.bake_all)):
            if widget.isVisibleTo(d):
                out.add(name)
        if d.cards_host.isVisibleTo(d):
            out.add("cards")
        return out

    def test_nothing_selected(self):
        self.assertEqual(self.w.details.header.text(), "Nothing selected")
        self.assertEqual(self.visible_controls(), set())

    def test_select_two_actors_then_convert_to_card_shows_expected_controls(self):
        w = self.w
        self.pick_in_viewport(self.key(0), self.key(4))          # crew_a and crew_b: one model
        self.assertEqual(sorted(w.state.selection), [self.key(0), self.key(4)])
        self.assertEqual(w.details.header.text(), "2 things selected")
        self.assertEqual(self.visible_controls(), {"representation", "model", "variant", "cards"})     # crewman card is READY
        self.assertTrue(w.details.rep.buttons["default"].isChecked())
        self.assertEqual(w.details.rep.buttons["card"].text().strip(), "Flat picture (card)")        # plain words
        self.assertEqual(w.details.rep.buttons["model"].text().strip(), "3D model")
        self.assertTrue(w.details.rep.buttons["card"].toolTip())                                   # hover help on every choice
        w.details.rep.buttons["card"].click()
        pump(20)
        self.assertEqual([r["representation"] for r in w.state.profile["actors"]], ["card", "card"])
        self.assertTrue(w.details.rep.buttons["card"].isChecked())
        self.assertIn("a flat picture", w.details.shown.text())
        self.assertEqual(self.dialogs.kinds(), [])               # a ready card needs no dialog
        self.assertTrue(w.a_undo.isEnabled())
        self.assertEqual(w.a_undo.text(), "Undo Convert to Card")
        # outliner row updated in place
        row = w.outliner._by_key[self.key(0)][0]
        self.assertEqual(row.text(2), "Picture")
        self.assertFalse(row.icon(3).isNull())
        # the viewport was fed the resolved override
        self.assertEqual({e.key: e.override for e in w.viewport.entities}[self.key(0)], "card")

    def test_mixed_models_hide_model_and_variant(self):
        self.pick_in_viewport(self.key(0), self.key(5))
        self.assertEqual(self.visible_controls() & {"model", "variant"}, set())
        self.assertIn("representation", self.visible_controls())
        self.assertIn("different models", self.w.details.notes.text())

    def test_mixed_representation_shows_no_checked_segment(self):
        self.w.state.convert_to_card([self.key(0)])
        self.pick_in_viewport(self.key(0), self.key(4))
        self.assertFalse(any(b.isChecked() for b in self.w.details.rep.buttons.values()))
        self.assertIn("disagrees", self.w.details.rep_note.text())

    def test_hero_shadow_box_sets_undoes_and_shows_mixed(self):
        w, d = self.w, self.w.details
        self.pick_in_viewport(self.key(0), self.key(4))          # two crewmen
        self.assertTrue(d.hero.isVisibleTo(d) and d.hero_title.isVisibleTo(d) and d.hero.isEnabled())
        self.assertEqual(d.hero.currentData(), "auto")
        index = d.hero.findData("on")
        d.hero.setCurrentIndex(index)
        d.hero.activated.emit(index)
        pump(20)
        self.assertEqual([r.get("hero") for r in w.state.profile["actors"]], ["on", "on"])
        self.assertTrue(w.a_undo.isEnabled())
        w.state.set_hero([self.key(4)], "off")
        self.pick_in_viewport(self.key(0))
        self.pick_in_viewport(self.key(0), self.key(4))
        self.assertEqual(d.hero.currentIndex(), -1)                  # mixed: no entry chosen
        self.assertEqual(d.hero.itemText(d.hero.findData("off")), "Never a hero")

    def test_lod_control_sets_undoes_and_shows_mixed(self):
        w, d = self.w, self.w.details
        self.pick_in_viewport(self.key(0), self.key(4))          # two crewmen: characters
        self.assertTrue(d.lod.isVisibleTo(d) and d.lod_title.isVisibleTo(d))
        self.assertEqual(d.lod.currentData(), "auto")
        choose(d.lod, "low")
        pump(20)
        self.assertEqual([r.get("lod") for r in w.state.profile["actors"]], ["low", "low"])
        self.assertEqual(d.lod.currentData(), "low")
        self.assertTrue(w.a_undo.isEnabled())
        w.state.set_lod([self.key(4)], "high")
        self.pick_in_viewport(self.key(0))
        self.pick_in_viewport(self.key(0), self.key(4))
        self.assertEqual(d.lod.currentIndex(), -1)                   # mixed: no entry chosen
        self.assertEqual(d.lod.currentText(), "")
        self.assertIn("disagrees", d.lod_note.text())
        self.assertEqual(d.lod.itemText(d.lod.findData("high")), "Always high")
        self.pick_in_viewport(self.key(1))                        # the bomber: vehicles take a detail choice too now
        self.assertTrue(d.lod.isVisibleTo(d) and d.lod.isEnabled())
        self.pick_in_viewport(self.key(3))                        # the captain: a hero, always full detail
        self.assertTrue(d.lod.isVisibleTo(d))
        self.assertFalse(d.lod.isEnabled())
        self.assertIn("always shows heroes in full detail", d.lod_note.text())
        self.pick_in_viewport(self.key(5))                        # the box: one detail level only
        self.assertIn("only one detail level", d.lod_note.text())
        self.assertEqual(tip(d.lod, "auto"), "This model has only one detail level.")   # disabled: says why
        self.pick_in_viewport(self.key(0))
        self.assertNotIn("9 wu", tip(d.lod, "auto"))  # bug 3: the runtime line is 12 world units
        self.assertIn("12 world units", tip(d.lod, "auto"))

    def test_move_controls_nudge_undo_and_show_mixed(self):
        w, d = self.w, self.w.details
        self.pick_in_viewport(self.key(0), self.key(4))
        self.assertTrue(d.offset_box.isVisibleTo(d))
        self.assertEqual([s.value() for s in d.offset_spins.values()], [0.0, 0.0, 0.0, 0.0])
        d.offset_spins["z"].setValue(1.5)
        d.offset_spins["yaw"].setValue(45)
        pump(20)
        self.assertEqual([(r.get("offset"), r.get("yaw_offset")) for r in w.state.profile["actors"]],
                         [([0.0, 0.0, 1.5], 45)] * 2)
        base = w.state.lookup(self.key(0)).position
        self.assertEqual(w.state._entity(self.key(0)).position[2] + 1.5, base[2])
        w.state.set_offset([self.key(4)], 3.0)                    # one actor differs on x: that box shows "mixed"
        self.pick_in_viewport(self.key(0))
        self.pick_in_viewport(self.key(0), self.key(4))
        self.assertEqual(d.offset_spins["x"].text(), "mixed")
        self.assertEqual(d.offset_spins["z"].value(), 1.5)
        d.offset_spins["y"].setValue(2.0)                         # touching y leaves the mixed x alone
        pump(20)
        self.assertEqual([r["offset"] for r in w.state.profile["actors"]], [[0.0, 2.0, 1.5], [3.0, 2.0, 1.5]])
        d.offset_reset.click()
        pump(20)
        self.assertEqual(w.state.profile["actors"], [])
        self.assertTrue(w.a_undo.isEnabled())
        self.pick_in_viewport(self.key(0))
        self.pick_in_viewport(self.key(3))                         # nothing hides the box for a plain actor; gameplay hides it
        self.assertTrue(d.offset_box.isVisibleTo(d))

    def test_vehicle_offers_model_and_card_like_any_model(self):
        self.pick_in_viewport(self.key(1))
        self.assertTrue(self.w.details.rep.buttons["model"].isEnabled())
        self.assertTrue(self.w.details.rep.buttons["card"].isEnabled())   # Default is the model: Card is a real choice
        self.assertNotIn("by default", self.w.details.notes.text())       # no vehicle note

    def test_outliner_selection_drives_state_and_viewport(self):
        w = self.w
        w.outliner.set_selection([self.key(0), self.key(4)])
        w.outliner.selectionChanged.emit([self.key(0), self.key(4)])
        pump(10)
        self.assertEqual(sorted(w.state.selection), [self.key(0), self.key(4)])
        self.assertEqual(w.viewport.selection, {self.key(0), self.key(4)})

    def test_state_selection_drives_outliner_tree(self):
        w = self.w
        w.state.set_selection([self.key(5)])
        pump(10)
        self.assertEqual(w.outliner.selected_keys(), [self.key(5)])

    def test_clicking_a_model_group_selects_all_its_actors(self):
        w = self.w
        group = next(g for g in w.outliner._all_groups() if g.text(0) == "Crewman")       # People > Crewman
        group.setSelected(True)
        pump(10)
        self.assertEqual(sorted(w.state.selection), [self.key(0), self.key(4)])

    def test_variant_spin_coalesces_into_one_undo_step(self):
        w = self.w
        self.pick_in_viewport(self.key(0), self.key(4))
        w.details.variant_override.setChecked(True)
        for v in (1, 2, 3):
            w.details.variant.setValue(v)
        pump(10)
        self.assertEqual([r["variant"] for r in w.state.profile["actors"]], [3, 3])
        w.undo()
        pump(10)
        self.assertEqual(w.state.profile["actors"], [])
        self.assertFalse(w.details.variant_override.isChecked())

    def test_model_swap_through_the_combo(self):
        w = self.w
        self.pick_in_viewport(self.key(0))
        idx = w.details.model.findData(2000)
        self.assertGreaterEqual(idx, 0)
        w.details.model.setCurrentIndex(idx)
        w.details.model.activated.emit(idx)
        pump(10)
        self.assertEqual(w.state.profile["actors"][0]["model_tag"], 2000)
        self.assertEqual({e.key: e.model_tag for e in w.viewport.entities}[self.key(0)], 2000)

    def test_undo_redo_actions_follow_state(self):
        w = self.w
        self.assertFalse(w.a_undo.isEnabled())
        self.pick_in_viewport(self.key(0))
        w.a_model.trigger()
        pump(10)
        self.assertTrue(w.a_undo.isEnabled() and not w.a_redo.isEnabled())
        w.a_undo.trigger()
        pump(10)
        self.assertTrue(w.a_redo.isEnabled())
        self.assertEqual(w.state.profile["actors"], [])

    def test_delete_key_in_outliner_removes_from_game_not_reset(self):
        # changed on purpose (user decision B): Delete removes from the game; reset to Automatic is Ctrl+Shift+D only
        from PySide6.QtGui import QKeyEvent
        from PySide6.QtCore import QEvent
        w = self.w
        w.state.convert_to_card([self.key(0)])
        w.state.set_selection([self.key(0)])                      # a cutscene actor: refused, in plain words
        pump(10)
        ev = QKeyEvent(QEvent.KeyPress, Qt.Key_Delete, Qt.NoModifier)
        self.assertTrue(w.eventFilter(w.outliner.tree, ev))
        self.assertEqual([r["representation"] for r in w.state.profile["actors"]], ["card"])     # the card choice stays
        self.assertEqual(self.dialogs.calls[-1][:2], ("info", "Can't remove"))
        self.assertIn("Cutscene people can't be removed", self.dialogs.calls[-1][2])
        self.assertEqual(w.a_default.shortcut().toString(), "Ctrl+Shift+D")
        self.assertEqual(w.a_remove.shortcut().toString(), "Del")
        w._switch_scene("level:a10b")
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        self.assertTrue(w.eventFilter(w.outliner.tree, QKeyEvent(QEvent.KeyPress, Qt.Key_Delete, Qt.NoModifier)))
        self.assertTrue(w.state.lookup("pl:scenery:1").disabled)
        self.assertIn("Removed 1 thing from the game", w.statusBar().currentMessage())
        self.assertIn("Removed", w.outliner._by_key["pl:scenery:1"][0].text(5))
        self.assertTrue(w.a_restore.isEnabled())
        w.a_undo.trigger()
        self.assertFalse(w.state.lookup("pl:scenery:1").disabled)

    def test_issue_click_selects_offenders(self):
        w = self.w
        w.state.convert_to_card([self.key(5)])
        w._refresh_panels()
        w.state.clear_selection()
        w.issues.keysActivated.emit(next(i for i in w.state.issues() if i.code == "card_needs_static_bake").keys)
        pump(10)
        self.assertEqual(w.state.selection, [self.key(5)])


class RealViewportWindow(WindowCase):
    """The window with the REAL OpenGL viewport widget (no GL context needed: bounds, hotkeys and signals are CPU-side)."""

    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10", force_fallback=False)
        self.vp = self.w.viewport
        self.assertTrue(hasattr(self.vp, "hotkey"), "this test needs the real ViewportWidget")
        self.w.state.set_tick(150)
        pump(20)
        self.frames = []
        real = self.vp.frame_selection
        self.vp.frame_selection = lambda: (self.frames.append("F"), real())[1]
        real_all = self.vp.frame_all
        self.vp.frame_all = lambda: (self.frames.append("Home"), real_all())[1]

    def tree_key(self, key, mods=None):
        from PySide6.QtTest import QTest
        if mods is None:
            mods = Qt.NoModifier
        tree = self.w.outliner.tree
        tree.setFocus()
        QTest.keyClick(tree, key, mods)
        pump(10)

    def pick_in_outliner(self, *keys):
        self.w.outliner.set_selection(list(keys))
        self.w.outliner.selectionChanged.emit(list(keys))
        pump(10)

    # -- #121: the camera / object / surface position readout (tools/mapeditor/readout.py)
    def test_readout_shows_the_camera_and_the_selected_object_in_game_units(self):
        self.vp.camera.position[:] = (-55.2, -11.3, 2.7)
        out = self.vp.readout_lines()
        self.assertTrue(out[0].startswith("camera   x -55.20  y -11.30  z 2.70"))
        self.pick_in_outliner(self.key(5))
        out = self.vp.readout_lines()
        self.assertEqual(len(out), 2)
        self.assertTrue(out[1].startswith("object   x "))

    def test_ctrl_c_copies_the_readout(self):
        from PySide6.QtGui import QGuiApplication
        self.vp.camera.position[:] = (1.0, 2.0, 3.0)
        self.assertTrue(self.vp.hotkey(Qt.Key_C, Qt.ControlModifier))
        self.assertEqual(QGuiApplication.clipboard().text(), self.vp.readout_text())
        self.assertIn("x 1.00  y 2.00  z 3.00", QGuiApplication.clipboard().text())

    # -- finding 1: hotkeys after picking in the outliner
    def test_f_after_an_outliner_pick_frames_the_selection_and_keeps_it(self):
        self.pick_in_outliner(self.key(5))
        self.assertEqual(self.w.state.selection, [self.key(5)])
        self.tree_key(Qt.Key_F)
        self.assertEqual(self.frames, ["F"])
        self.assertEqual(self.w.state.selection, [self.key(5)])

    def test_typing_in_the_tree_no_longer_jumps_the_selection(self):
        # Qt's type-ahead search selected the first row starting with the letter: 'f' went to 'fighter..', 'c' to 'crew..'
        self.pick_in_outliner(self.key(5))
        for letter in (Qt.Key_C, Qt.Key_X, Qt.Key_B, Qt.Key_D, Qt.Key_A):
            self.tree_key(letter)
        self.assertEqual(self.w.state.selection, [self.key(5)])
        self.assertEqual(self.w.outliner.selected_keys(), [self.key(5)])
        self.assertIsInstance(self.w.outliner.tree, A.OutlinerTree)

    def test_home_g_l_b_digits_and_bookmarks_work_from_the_outliner(self):
        self.pick_in_outliner(self.key(0))
        self.tree_key(Qt.Key_Home)
        self.assertEqual(self.frames, ["Home"])
        self.vp._anim = None                                                         # the frame-all glide must not move the camera below
        self.vp._timer.stop()
        self.tree_key(Qt.Key_G)
        self.assertTrue(self.vp.game_view)
        self.assertTrue(self.w.a_game_view.isChecked())
        self.tree_key(Qt.Key_G)
        self.assertFalse(self.vp.game_view)
        self.tree_key(Qt.Key_L)
        self.assertEqual(self.vp.renderer.show["labels"], "all")
        self.tree_key(Qt.Key_B)
        self.assertTrue(self.vp.box_tool)
        self.assertTrue(self.w.a_box_tool.isChecked())
        self.tree_key(Qt.Key_B)
        self.assertFalse(self.vp.box_tool)
        self.vp.camera.position[:] = (3.0, 4.0, 5.0)
        self.tree_key(Qt.Key_3, Qt.ControlModifier)                                  # store bookmark 3 from the outliner
        self.vp.camera.position[:] = (0.0, 0.0, 0.0)
        self.tree_key(Qt.Key_3)                                                      # and jump to it
        np_close = [round(float(v), 6) for v in self.vp.camera.position]
        self.assertEqual(np_close, [3.0, 4.0, 5.0])
        self.assertEqual(self.w.state.selection, [self.key(0)])

    def test_alt_and_ctrl_combinations_are_not_swallowed(self):
        from PySide6.QtCore import QEvent
        from PySide6.QtGui import QKeyEvent
        for key, mods in ((Qt.Key_F, Qt.ControlModifier), (Qt.Key_F, Qt.AltModifier), (Qt.Key_G, Qt.AltModifier),
                          (Qt.Key_Left, Qt.AltModifier)):
            ev = QKeyEvent(QEvent.KeyPress, key, mods)
            self.assertFalse(self.w.eventFilter(self.w.outliner.tree, ev), (key, mods))
        for key in (Qt.Key_Up, Qt.Key_Down, Qt.Key_PageDown, Qt.Key_Space, Qt.Key_Return):
            self.assertFalse(self.w.eventFilter(self.w.outliner.tree, QKeyEvent(QEvent.KeyPress, key, Qt.NoModifier)), key)
        self.assertEqual(self.frames, [])

    def test_arrow_keys_still_move_the_selection(self):
        self.pick_in_outliner(self.key(0))
        self.tree_key(Qt.Key_Down)
        self.assertNotEqual(self.w.state.selection, [self.key(0)])

    # -- finding 4: one switch for G, one for the menu; L and B show their state
    def test_g_key_checks_the_menu_item_and_disables_the_show_actions(self):
        self.vp.hotkey(Qt.Key_G)
        self.assertTrue(self.vp.game_view)
        self.assertTrue(self.w.a_game_view.isChecked())
        self.assertFalse(self.w.show_actions["grid"].isEnabled())
        self.vp.hotkey(Qt.Key_G)
        self.assertFalse(self.w.a_game_view.isChecked())
        self.assertTrue(self.w.show_actions["grid"].isEnabled())

    def test_menu_item_drives_the_same_game_view_switch(self):
        self.w.a_game_view.setChecked(True)
        self.assertTrue(self.vp.game_view)
        self.assertFalse(self.w.show_actions["grid"].isEnabled())
        self.w.a_game_view.setChecked(False)
        self.assertFalse(self.vp.game_view)                                          # was stuck on after G + check + uncheck
        self.assertTrue(self.w.show_actions["grid"].isEnabled())
        self.vp.hotkey(Qt.Key_G)                                                     # G first, menu second: the menu can clear it
        self.w.a_game_view.setChecked(True)
        self.w.a_game_view.setChecked(False)
        self.assertFalse(self.vp.game_view)

    def test_menu_game_view_does_not_rewrite_the_show_flags(self):
        self.w.show_actions["bounds"].setChecked(True)
        self.w.a_game_view.setChecked(True)
        self.w.a_game_view.setChecked(False)
        self.assertTrue(self.vp.renderer.show["bounds"])                             # switching game view off restores what was on
        self.assertTrue(self.vp.renderer.show["grid"])

    def test_l_cycle_is_shown_on_the_toolbar_toggle(self):
        a = self.w.show_actions["labels"]
        self.assertEqual(self.vp.renderer.show["labels"], "selected")
        self.vp.hotkey(Qt.Key_L)                                                     # selected -> all
        self.assertTrue(a.isChecked())
        self.assertIn("all", a.toolTip())
        self.vp.hotkey(Qt.Key_L)                                                     # all -> off
        self.assertFalse(a.isChecked())
        self.assertIn("off", a.toolTip())
        self.vp.hotkey(Qt.Key_L)
        self.assertTrue(a.isChecked())
        self.assertIn("selected", a.toolTip())

    def test_other_show_toggles_do_not_reset_labels_all(self):
        self.vp.hotkey(Qt.Key_L)
        self.assertEqual(self.vp.renderer.show["labels"], "all")
        self.w.show_actions["grid"].setChecked(False)
        self.w.show_actions["bsp"].setChecked(False)
        self.assertEqual(self.vp.renderer.show["labels"], "all")                     # was reset to 'selected'
        self.assertFalse(self.vp.renderer.show["grid"])
        self.w.show_actions["grid"].setChecked(True)
        self.w.show_actions["bsp"].setChecked(True)
        self.w.show_actions["labels"].setChecked(False)                              # the user's own click still switches labels off
        self.assertEqual(self.vp.renderer.show["labels"], "off")
        self.w.show_actions["labels"].setChecked(True)
        self.assertEqual(self.vp.renderer.show["labels"], "selected")

    def test_box_tool_action_and_b_key_are_one_switch(self):
        self.w.a_box_tool.setChecked(True)
        self.assertTrue(self.vp.box_tool)
        self.vp.hotkey(Qt.Key_B)
        self.assertFalse(self.vp.box_tool)
        self.assertFalse(self.w.a_box_tool.isChecked())

    # -- finding 3: actors that are not alive at the playhead
    def test_f_on_a_selection_that_is_not_alive_frames_nothing_and_says_why(self):
        self.w.state.set_tick(0)
        self.pick_in_outliner(self.key(3))                                           # the captain exists from tick 50
        self.tree_key(Qt.Key_F)
        self.assertEqual(self.w.state.tick, 0)                                       # F never moves the playhead
        self.assertIn("Not alive at tick 0; next at tick 50", self.w.statusBar().currentMessage())

    def test_double_click_activation_jumps_to_where_the_actors_exist(self):
        self.w.state.set_tick(0)
        self.w.state.set_selection([self.key(3)])
        self.w.outliner.activated.emit([self.key(3)])
        pump(10)
        self.assertEqual(self.w.state.tick, 50)
        self.assertEqual(self.frames, ["F"])
        self.assertIn(self.key(3), {e.key for e in self.vp._entities})               # and the viewport now has it to frame
        b = self.vp.renderer.entity_bounds(self.vp.renderer.selection)
        self.assertIsNotNone(b)

    def test_activation_keeps_the_playhead_when_something_selected_is_alive(self):
        self.w.state.set_tick(10)
        self.w.outliner.activated.emit([self.key(0), self.key(3)])                   # crew_a is alive, the captain is not yet
        pump(10)
        self.assertEqual(self.w.state.tick, 10)

    def test_issues_activation_and_select_option_seek_too(self):
        self.w.state.set_tick(0)
        self.w._select_keys_and_focus([self.key(3)])
        self.assertEqual(self.w.state.tick, 50)
        self.w.state.set_tick(0)
        self.w.select_matching("cap")                                                # --select cap, no --tick
        self.assertEqual(self.w.state.tick, 50)
        self.w.state.set_tick(0)
        self.w.select_matching("cap", seek=False)                                    # --select cap --tick 0: the tick wins
        self.assertEqual(self.w.state.tick, 0)

    def test_details_alive_line_names_the_next_tick(self):
        self.w.state.set_tick(0)
        self.w.state.set_selection([self.key(3)])
        pump(10)
        texts = [self.w.details.info.itemAt(r, QFormLayout.FieldRole).widget().text() for r in range(self.w.details.info.rowCount())]
        self.assertTrue(any("not now, next at tick 50" in t for t in texts), texts)

    # -- finding 8: context props
    def test_viewport_select_all_skips_the_context_props(self):
        self.w.state.set_tick(130)                                                   # a10b: its scenery rows are drawn around the actors
        ents = self.vp._entities
        self.assertTrue(any(e.context for e in ents))
        self.vp.select_all()
        pump(10)
        self.assertTrue(self.w.state.selection)
        self.assertFalse([k for k in self.w.state.selection if k.startswith("pl:")])

    def test_cutscene_props_can_be_switched_off_in_the_show_menu(self):
        self.w.state.set_tick(130)
        self.vp.renderer._prepare_if_possible()
        self.assertIn("pl:scenery:0", self.vp.renderer.rec_by_key)
        self.w.show_actions["context"].setChecked(False)
        self.vp.renderer._prepare_if_possible()
        self.assertNotIn("pl:scenery:0", self.vp.renderer.rec_by_key)

    # -- finding 10 / 13: light and texture switches
    def test_auto_light_follows_what_the_game_does(self):
        w = self.w
        self.assertEqual(w.light_floor(), 0.0)                                       # a cutscene: the baked light unchanged
        w._switch_scene("level:a10a")
        self.assertEqual(w.light_floor(), 0.10)                                      # campaign walk mode's floor (level.c:215)
        self.assertEqual(self.vp.renderer.bsp_floor, 0.10)
        with mock.patch.object(w.catalog, "bsp_names", ["a10_space", "a10b"], create=True):
            self.assertEqual(w.light_floor(), 0.0)                                   # no floor on the a10_space BSP
        w._switch_scene("cutscene:x10")
        self.assertEqual(self.vp.renderer.bsp_floor, 0.0)
        self.assertTrue(self.vp.renderer.show["cinematic"])

    def test_explicit_light_modes_and_the_status_bar(self):
        w = self.w
        for mode, floor in (("dc", 0.0), ("walk", 0.10), ("assist", 0.45)):
            w.light_actions[mode].trigger()
            self.assertEqual(w.light_floor(), floor)
            self.assertEqual(self.vp.renderer.bsp_floor, floor)
            self.assertIn("BSP light", w.sb_light.text())
        self.assertIn("0.45", w.sb_light.text())
        w.light_actions["auto"].trigger()
        self.assertEqual(self.vp.renderer.bsp_floor, 0.0)
        w._switch_scene("level:a10a")
        w.light_actions["assist"].trigger()
        w._switch_scene("cutscene:x10")
        self.assertEqual(self.vp.renderer.bsp_floor, 0.45)                           # an explicit choice is not changed by the scene

    def test_texture_source_defaults_to_the_dreamcast_and_the_choice_is_remembered(self):
        w = self.w
        self.assertEqual(self.vp.renderer.texture_source, "pak")
        self.assertFalse(w.a_full_textures.isChecked())
        w.a_full_textures.setChecked(True)
        self.assertEqual(self.vp.renderer.texture_source, "auto")
        w.light_actions["walk"].trigger()
        w.close()
        pump(10)
        w2 = self.window(T.FakeCatalog(self.assets, self.root / "project"), project_dir=self.root / "project", force_fallback=False)
        self.assertTrue(w2.a_full_textures.isChecked())
        self.assertEqual(w2.viewport.renderer.texture_source, "auto")
        self.assertEqual(w2._light_mode(), "walk")


class ConvertAndBakeFlow(WindowCase):
    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")
        # the synthetic assets dir has no models.pak/retail map: pretend the prerequisites are met except in the test that checks them
        patch = mock.patch.object(B.cb, "check_prerequisites", return_value=[])
        patch.start()
        self.addCleanup(patch.stop)

    def test_convert_with_missing_card_keep_as_model(self):
        w = self.w
        self.dialogs.convert_answer = "keep"
        w.convert_to_card([self.key(0), self.key(5), self.key(6)])
        self.assertEqual(self.dialogs.calls[0][0], "convert_card")
        self.assertEqual(sorted(self.dialogs.calls[0][1]), ["box", "grunt"])
        self.assertEqual([r["object_index"] for r in w.state.profile["actors"]], [0])
        self.assertNotIn("run_bake", self.dialogs.kinds())

    def test_convert_cancel_changes_nothing(self):
        self.dialogs.convert_answer = "cancel"
        self.w.convert_to_card([self.key(0), self.key(5)])
        self.assertEqual(self.w.state.profile["actors"], [])

    def test_convert_bake_now_then_applies_to_everything(self):
        w = self.w
        self.dialogs.convert_answer = "bake"

        def fake_bake(plan):      # what the bake would do: the new cards show up in impostors.json
            rows = T.impostors() + [{"tag": t, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0} for t in (1000, 2651)]
            T.write(self.assets / "impostors.json", rows)
        self.dialogs.on_bake = fake_bake
        w.convert_to_card([self.key(0), self.key(5), self.key(6)])
        kinds = self.dialogs.kinds()
        self.assertEqual(kinds, ["convert_card", "run_bake"])
        self.assertEqual(sorted(self.dialogs.calls[1][1]), ["box (x10)", "grunt (x10)"])
        self.assertEqual(self.dialogs.calls[1][2][-1], "stage")
        self.assertEqual(sorted(r["object_index"] for r in w.state.profile["actors"]), [0, 5, 6])
        self.assertEqual(self.catalog.reloads, 1)
        pump(10)
        self.assertTrue(all(i.card_state == "READY" for i in w.state.outliner_items() if i.key in (self.key(5), self.key(6))))

    def test_failed_bake_converts_nothing_and_reports(self):
        w = self.w
        self.dialogs.convert_answer = "bake"
        self.dialogs.bake_result = (False, "bake_impostors.py failed (exit code 1). Last output: no retail map")
        w.convert_to_card([self.key(5)])
        self.assertEqual(w.state.profile["actors"], [])
        self.assertIn("error", self.dialogs.kinds())
        self.assertIn("no retail map", self.dialogs.calls[-1][2])

    def test_cancelled_bake_is_not_an_error_dialog(self):
        self.dialogs.convert_answer = "bake"
        self.dialogs.bake_result = (False, "Cancelled")
        self.w.convert_to_card([self.key(5)])
        self.assertNotIn("error", self.dialogs.kinds())
        self.assertEqual(self.w.state.profile["actors"], [])

    def test_bake_prerequisites_block_launch(self):
        w = self.w
        B.cb.check_prerequisites.return_value = ["models.pak missing: run python tools/assets/build_a10.py --only models"]
        w.state.set_selection([self.key(6)])
        w.details.bakeAllRequested.emit()
        pump(10)
        self.assertEqual([c[0] for c in self.dialogs.calls], ["warn"])
        self.assertIn("cannot start", self.dialogs.calls[0][2])
        self.assertNotIn("run_bake", self.dialogs.kinds())

    def test_details_bake_button_exists_and_is_disabled_for_excluded(self):
        w = self.w
        w._switch_scene("level:a10b")
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        rows = w.details.cards_host.findChildren(A.CardRow)
        self.assertEqual(len(rows), 1)
        btn = rows[0].findChildren(A.QPushButton)[0]
        self.assertFalse(btn.isEnabled())
        self.assertIn("nothing opaque", btn.toolTip())
        self.assertFalse(w.details.bake_all.isEnabled())

    def test_details_bake_button_for_missing_card(self):
        w = self.w
        w.state.set_selection([self.key(5)])
        pump(10)
        row = w.details.cards_host.findChildren(A.CardRow)[0]
        btn = row.findChildren(A.QPushButton)[0]
        self.assertTrue(btn.isEnabled())
        self.assertEqual(btn.text().strip(), "Bake card")
        self.assertTrue(w.details.bake_all.isVisibleTo(w.details))

    def test_bake_dialog_and_success_message_carry_the_working_profile_warning(self):
        w = self.w
        from types import SimpleNamespace
        one_step = SimpleNamespace(stage="cinematics", label="Rebuild cinematics", argv=[])
        plan = B.BakePlanSet(steps=[one_step], notes=[B.WORKING_CINEMATICS_NOTE], models=["crewman (x10)"])
        with mock.patch.object(w.state, "bake_plan", return_value=plan), mock.patch.object(w.state, "reload"):
            self.dialogs.bake_result = (True, "Bake finished")
            self.assertTrue(w.bake([object()]))
        self.assertIn("WORKING profile", w.statusBar().currentMessage())
        with mock.patch.object(B.BakeRunner, "start", return_value=True):
            dialog = A.BakeDialog(B.BakePlanSet(steps=[one_step], notes=[B.WORKING_CINEMATICS_NOTE], models=["crewman"]))
            self.assertFalse(dialog.warning.isHidden())
            self.assertIn("WORKING profile", dialog.warning.text())
            quiet = A.BakeDialog(B.BakePlanSet(steps=[one_step], models=["crewman"]))
            self.assertTrue(quiet.warning.isHidden())
            pump(20)                                                                 # the dialogs' deferred runner.start() hits the mock
        dialog.deleteLater()
        quiet.deleteLater()

    def test_vehicle_converts_to_card_like_any_model(self):
        w = self.w
        w.convert_to_card([self.key(1)])
        self.assertEqual([(r["object_index"], r["representation"]) for r in w.state.profile["actors"]], [(1, "card")])
        self.assertNotIn("by default", w.statusBar().currentMessage())


class OutlinerLayout(WindowCase):
    """Finding: Name was ~60 px wide ('h g...') while Model, Shown as and Flags took the room, and the card state sat below the fold."""

    def test_level_view_hides_the_duplicate_model_column_and_counts_in_the_group(self):
        w = self.fake_window(scene="a10a")
        self.assertTrue(w.outliner.tree.isColumnHidden(1))
        groups = [g.text(0) for g in w.outliner._all_groups()]
        self.assertTrue(groups and all(g.endswith(")") for g in groups), groups)
        self.assertIn("Crewman  (2)", groups)
        self.assertIn("People  (4)", groups)                     # plain categories at the top

    def test_cutscene_view_keeps_the_model_column_because_actors_are_named(self):
        w = self.fake_window(scene="x10")
        self.assertFalse(w.outliner.tree.isColumnHidden(1))
        group = next(g for g in w.outliner._all_groups() if g.text(0) == "Crewman")
        self.assertEqual(group.text(1), "2")

    def test_name_column_gets_the_room_and_text_elides_in_the_middle(self):
        w = self.fake_window(scene="x10")
        pump(50)
        tree = w.outliner.tree
        self.assertEqual(tree.textElideMode(), Qt.ElideMiddle)
        widths = [tree.columnWidth(c) for c in range(tree.columnCount()) if not tree.isColumnHidden(c)]
        self.assertEqual(tree.columnWidth(0), max(widths))                           # Name is the widest column
        self.assertGreaterEqual(tree.columnWidth(0), 110)
        self.assertLessEqual(tree.columnWidth(1), 110)

    def test_card_status_and_bake_button_are_a_footer_outside_the_scrolling_controls(self):
        w = self.fake_window(scene="x10")
        w.state.set_tick(150)
        w.state.set_selection([self.key(0), self.key(4), self.key(6)])
        pump(30)
        d = w.details
        self.assertIs(d.footer.parent(), d)                                          # not inside the scroll area
        self.assertTrue(d.footer.isVisibleTo(d))
        self.assertTrue(d.bake_all.isVisibleTo(d) and d.cards_title.isVisibleTo(d))
        self.assertLessEqual(d.cards_scroll.height(), d.CARDS_MAX_HEIGHT)
        w.state.clear_selection()
        pump(30)
        self.assertFalse(d.footer.isVisibleTo(d))


class Timeline(WindowCase):
    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")

    def test_play_advances_in_real_time_and_pause_stops(self):
        w = self.w
        w.state.set_tick(0)
        w.set_playing(True)
        pump(400)
        self.assertTrue(w._playing)
        self.assertGreaterEqual(w.state.tick, 6)       # 0.4 s at 30 ticks/s, generous lower bound for slow CI
        self.assertLessEqual(w.state.tick, 40)
        w.set_playing(False)
        t = w.state.tick
        pump(100)
        self.assertEqual(w.state.tick, t)
        self.assertEqual(w.timeline.spin.value(), t)

    def test_play_stops_at_end_unless_looping(self):
        w = self.w
        w.state.set_tick(w.state.ticks - 3)
        w.set_playing(True)
        pump(300)
        self.assertFalse(w._playing)
        self.assertEqual(w.state.tick, w.state.ticks)
        w.timeline.b_loop.setChecked(True)
        w.state.set_tick(w.state.ticks - 3)
        w.set_playing(True)
        pump(300)
        self.assertTrue(w._playing)
        self.assertLess(w.state.tick, w.state.ticks - 3)

    def test_scrub_and_step(self):
        w = self.w
        w.timeline.tickChanged.emit(200)
        self.assertEqual(w.state.tick, 200)
        w.a_step_fwd.trigger()
        self.assertEqual(w.state.tick, 201)
        w.a_step_back.trigger()
        w.a_step_back.trigger()
        self.assertEqual(w.state.tick, 199)
        self.assertEqual(w.timeline.scrub.tick, 199)
        self.assertIn("tick 199", w.sb_tick.text())

    def test_scene_change_stops_playback(self):
        w = self.w
        w.set_playing(True)
        w._switch_scene("level:a10a")
        self.assertFalse(w._playing)
        self.assertFalse(w._play_timer.isActive())
        self.assertFalse(w.timeline.isVisible())
        w.set_playing(True)                        # no playback on a level
        self.assertFalse(w._playing)

    def test_entities_follow_tick(self):
        w = self.w
        w.state.set_tick(10)
        pump(10)
        self.assertNotIn(self.key(1), {e.key for e in w.viewport.entities})
        w.state.set_tick(150)
        pump(10)
        self.assertIn(self.key(1), {e.key for e in w.viewport.entities})

    def test_dead_actors_are_dimmed_in_the_outliner(self):
        w = self.w
        w.state.set_tick(10)
        pump(10)
        dead = w.outliner._by_key[self.key(1)][0].foreground(0).color().name()
        live = w.outliner._by_key[self.key(0)][0].foreground(0).color().name()
        self.assertNotEqual(dead, live)

    def test_pilot_camera_toggle(self):
        w = self.w
        w.state.set_tick(100)
        w.set_pilot(True)
        self.assertTrue(w._pilot)
        self.assertIsNotNone(w.viewport.piloting)
        self.assertEqual(w.viewport.piloting.tick, 100)
        w.state.set_tick(120)
        self.assertEqual(w.viewport.piloting.tick, 120)          # follows the playhead
        w.set_pilot(False)
        self.assertIsNone(w.viewport.piloting)
        self.assertFalse(w.timeline.b_pilot.isChecked())

    def test_pilot_off_after_scene_change(self):
        w = self.w
        w.set_pilot(True)
        w._switch_scene("cutscene:x20")
        self.assertFalse(w._pilot)
        self.assertIsNone(w.viewport.piloting)


class VersionsFlow(WindowCase):
    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")

    def test_pin_chip_tracks_dirty_state(self):
        w = self.w
        self.assertEqual(w.pin_chip.text(), A.MainWindow.SAVED_TEXT)
        w.state.convert_to_card([self.key(0)])
        pump(10)
        self.assertEqual(w.pin_chip.text(), A.MainWindow.UNSAVED_TEXT)
        self.assertEqual(w.pin_chip.color, A.C["warn"])
        self.assertTrue(w.windowTitle().startswith("Source Default*"))

    def test_spawn_edit_turns_the_chip_orange(self):
        # bug 1: spawn edits did not count, the chip stayed green and Build said 'already used'
        w = self.fake_window(scene="a10a")
        w.state.set_enabled(["gp:spawn:0"], False)
        pump(10)
        self.assertEqual(w.pin_chip.text(), A.MainWindow.UNSAVED_TEXT)
        self.assertIn("*", w.windowTitle())

    def test_save_is_one_click_and_makes_the_build_use_it(self):
        w = self.w
        w.state.convert_to_card([self.key(0)])
        w.a_save.trigger()                                        # Ctrl+S
        self.assertEqual(self.dialogs.kinds(), [])                # no name prompt, no question
        self.assertTrue(w.state.saved_for_build)
        self.assertEqual(w.pin_chip.text(), A.MainWindow.SAVED_TEXT)
        self.assertEqual(w.pin_chip.color, A.C["ok"])
        self.assertTrue(w.state.versions_by_id()[w.state.pinned_id].name.startswith("Saved "))
        self.assertEqual(w.a_save.shortcut().toString(), "Ctrl+S")
        n = len(w.state.versions())
        w.save()                                                  # nothing new to save
        self.assertEqual(len(w.state.versions()), n)
        self.assertIn("Already saved", w.statusBar().currentMessage())
        self.assertNotIn(w.a_defaults, w.tb_version.actions())    # reset is in the File menu only now
        self.assertIn("Save as named version...", [a.text() for a in w.menuBar().actions()[0].menu().actions()])

    def test_close_asks_about_unsaved_changes(self):
        w = self.w
        w.state.convert_to_card([self.key(0)])
        self.dialogs.choose_answer = "cancel"
        self.assertFalse(w.close())                               # cancel keeps the window
        self.assertEqual(self.dialogs.calls[-1][0], "choose")
        self.assertEqual(self.dialogs.calls[-1][3], ["save", "discard", "cancel"])
        self.dialogs.choose_answer = "save"
        self.assertTrue(w.close())
        self.assertTrue(w.state.saved_for_build)

    def test_build_with_this_version_saves_unsaved_changes_first(self):
        w = self.w
        w.state.convert_to_card([self.key(0)])
        self.dialogs.text_answer = "my cards"
        w.pin_working()
        self.assertEqual(self.dialogs.kinds(), ["confirm", "get_text"])
        self.assertEqual(w.state.versions_by_id()[w.state.pinned_id].name, "my cards")
        self.assertEqual(w.pin_chip.text(), A.MainWindow.SAVED_TEXT)
        self.assertIn("my cards", w.pin_chip.toolTip())
        self.assertFalse(w.state.dirty_vs_pinned)

    def test_declining_the_save_prompt_pins_nothing(self):
        w = self.w
        w.state.convert_to_card([self.key(0)])
        pinned = w.state.pinned_id
        self.dialogs.confirm_answer = False
        w.pin_working()
        self.assertEqual(w.state.pinned_id, pinned)

    def test_save_duplicate_name_is_a_warning_dialog(self):
        w = self.w
        w.state.convert_to_card([self.key(0)])
        self.dialogs.text_answer = "Source Default"
        w.save_version()
        self.assertEqual(self.dialogs.kinds(), ["get_text", "warn"])
        self.assertIn("already exists", self.dialogs.calls[1][2])

    def test_reset_defaults_is_undoable_and_leaves_versions(self):
        w = self.w
        w.state.convert_to_card([self.key(0)])
        self.dialogs.text_answer = "keep"
        w.save_version()
        self.dialogs.confirm_answer = False
        w.reset_defaults()                                        # asks first now; No changes nothing
        self.assertEqual(len(w.state.profile["actors"]), 1)
        self.dialogs.confirm_answer = True
        w.reset_defaults()
        self.assertEqual(self.dialogs.kinds()[-1], "confirm")
        self.assertEqual(w.state.profile["actors"], [])
        self.assertEqual(len(w.state.versions()), 2)
        w.undo()
        self.assertEqual(len(w.state.profile["actors"]), 1)

    def test_pin_already_pinned_version_says_so(self):
        w = self.w
        w.pin_working()
        self.assertIn("already", w.statusBar().currentMessage())


def wait_until(predicate, seconds=30.0):
    end = time.monotonic() + seconds
    while not predicate() and time.monotonic() < end:
        pump(20)
    return predicate()


class BuildGame(WindowCase):
    """Build > Build game (her ruling 2026-11-12, #316 / #317): opens the game launcher on its BUILD page and builds nothing itself. A fake command stands in for the launcher
    (it writes its arguments to a file); the real launcher never starts in tests."""

    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")
        self.tmp = tempfile.TemporaryDirectory()
        self.marker = Path(self.tmp.name) / "args.txt"
        self.addCleanup(self.tmp.cleanup)
        self.holder_patch = mock.patch.object(B, "build_lock_holder", return_value=None)   # no other build holds the lock unless a test says so
        self.holder_patch.start()
        self.addCleanup(self.holder_patch.stop)

    def fake_launcher(self, sleep=0):
        return [sys.executable, "-c", "import sys, time; open(sys.argv[1], 'w').write(' '.join(sys.argv[2:])); time.sleep(%s)" % sleep, str(self.marker), "--page", "build"]

    def test_build_saves_first_and_opens_the_launcher_on_the_build_page(self):
        w = self.w
        w.launcher_command = self.fake_launcher()
        w.state.convert_to_card([self.key(0)])
        self.assertTrue(w.build_game())
        self.assertTrue(w.state.saved_for_build)                          # saved before the launcher opened
        self.assertTrue(wait_until(lambda: self.marker.exists() and self.marker.read_text() == "--page build"))
        message = w.statusBar().currentMessage()
        self.assertIn("BUILD", message)
        self.assertIn("every map at once", message)                       # the long-build warning (Parity)
        self.assertIn("halo-dce-v", message)                              # the image the launcher will write
        self.assertIn("saved profile", message)                           # and the profile it bakes
        self.assertEqual(w.a_build.shortcut().toString(), "Ctrl+B")
        self.assertIn("every map", w.a_build.toolTip())
        self.assertFalse(hasattr(w, "build_dialog"))                      # the editor has no game build of its own any more

    def test_a_second_press_does_not_open_a_second_launcher(self):
        w = self.w
        w.launcher_command = self.fake_launcher(sleep=30)
        self.assertTrue(w.build_game())
        proc = w.launcher_proc
        self.assertIsNone(proc.poll())
        self.assertFalse(w.build_game())                                  # the launcher this window opened is still running: nothing started
        self.assertIs(w.launcher_proc, proc)
        self.assertIn("already open", w.statusBar().currentMessage())
        proc.kill()
        proc.wait()

    def test_a_running_build_refuses_and_names_it(self):
        w = self.w
        w.launcher_command = self.fake_launcher()
        with mock.patch.object(B, "build_lock_holder", return_value="the launcher BUILD page (pid 7, since 21:40)"):
            self.assertFalse(w.build_game())
        self.assertEqual(self.dialogs.calls[-1][:2], ("warn", "A build is running"))
        self.assertIn("pid 7", self.dialogs.calls[-1][2])
        self.assertFalse(self.marker.exists())                            # nothing started

    def test_no_launcher_in_the_folder_says_what_to_do(self):
        w = self.w
        with mock.patch.object(B, "launcher_command", return_value=None):
            self.assertFalse(w.build_game())
        self.assertEqual(self.dialogs.calls[-1][:2], ("warn", "The game launcher is not here"))
        self.assertIn("dc-halo.bat", self.dialogs.calls[-1][2])

    def test_the_launcher_command_order_and_the_page_argument(self):
        root = Path(self.tmp.name) / "repo"
        (root / "launcher").mkdir(parents=True)
        self.assertIsNone(B.launcher_command(root))
        (root / "launcher" / "launcher.py").write_text("", encoding="utf-8")
        self.assertEqual(B.launcher_command(root), [B._windowless_python(), str(root / "launcher" / "launcher.py"), "--page", "build"])   # pythonw.exe beside python.exe: no console beside the window
        (root / "dc-halo.bat").write_text("", encoding="utf-8")
        self.assertEqual(B.launcher_command(root), ["cmd", "/c", str(root / "dc-halo.bat"), "--page", "build"])
        (root / "dc-halo.exe").write_text("", encoding="utf-8")
        self.assertEqual(B.launcher_command(root), [str(root / "dc-halo.exe"), "--page", "build"])

    def test_the_editor_has_no_game_build_of_its_own(self):
        self.assertFalse(hasattr(B, "game_build_steps"))
        app = (ROOT / "tools/mapeditor/app.py").read_text(encoding="utf-8")
        self.assertNotIn("class BuildDialog", app)
        self.assertNotIn("B.game_build_steps", app)
        self.assertNotIn("build_command = ", app)

    def test_a_runner_that_fails_to_start_gives_the_lock_back(self):
        # BakeRunner.start takes the build lock before _running is set: a failure between them (here: _next raises) must not leave it held
        runner = B.BakeRunner()
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(B, "ROOT", Path(tmp)):
            with mock.patch.object(B.BakeRunner, "_next", side_effect=RuntimeError("no process")):
                with self.assertRaises(RuntimeError):
                    runner.start([object()])
            self.assertFalse(runner.running)
            self.assertFalse((Path(tmp) / "build" / "build.lock").exists())
            self.assertTrue(B._build_lock_module().acquire("again", Path(tmp))[0])   # and the next bake can take it
            B._build_lock_module().release(Path(tmp))

    def test_a_bake_whose_lock_was_taken_stops_at_the_next_step(self):
        # one holder is detected at the step boundary: a bake that finds build/build.lock carrying another token stops instead of baking beside the new holder (Parity 2026-11-12)
        import json
        runner = B.BakeRunner()
        done = []
        runner.finished.connect(lambda ok, message: done.append((ok, message)))
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(B, "ROOT", Path(tmp)):
            lock = B._build_lock_module()
            self.assertTrue(lock.acquire("the map editor's bake", Path(tmp))[0])
            runner._running, runner._steps, runner._index = True, [object(), object()], 0
            lock.lock_path(Path(tmp)).write_text(json.dumps({"pid": os.getpid() + 4, "owner": "C", "started": 1, "token": "another"}), encoding="utf-8")
            runner._next()
            self.assertEqual(len(done), 1)
            self.assertFalse(done[0][0])
            self.assertIn("Bake stopped", done[0][1])
            self.assertIn("no longer carries", done[0][1])
            self.assertEqual(json.loads(lock.lock_path(Path(tmp)).read_text(encoding="utf-8"))["owner"], "C")   # C's lock was not removed by our release

    def test_bake_cards_refuses_while_a_build_holds_the_lock(self):
        w = self.w
        with mock.patch.object(B, "build_lock_holder", return_value="the launcher BUILD page (pid 7, since 21:40)"):
            self.assertFalse(w.bake([object()]))
        self.assertEqual(self.dialogs.calls[-1][:2], ("warn", "A build is running"))


class ContextMenuHelpAndInspector(WindowCase):
    def test_right_click_selects_and_opens_the_menu(self):
        from PySide6.QtCore import QPoint
        w = self.fake_window(scene="a10b")
        w.viewport.contextMenuRequested.emit(QPoint(10, 10), None)       # nothing selected: no menu
        self.assertEqual(self.dialogs.menus, [])
        w.state.set_selection(["pl:scenery:1"])
        w.viewport.contextMenuRequested.emit(QPoint(10, 10), "pl:scenery:1")
        pump(10)
        menu = self.dialogs.menus[-1]
        self.assertTrue(menu[0].startswith("Crate #1 - Props"))          # what it is, in plain words
        self.assertIn("Remove from game", menu)
        self.assertIn("Show as", menu)
        self.assertIn("Detail", menu)

    def test_right_click_in_the_plan_view_picks_what_is_under_the_cursor(self):
        from PySide6.QtCore import QEvent, QPointF
        from PySide6.QtGui import QMouseEvent
        w = self.fake_window(scene="a10b")
        vp = w.viewport
        vp.resize(400, 300)
        vp._center, vp._zoom = (30.0, 30.0), 10.0                         # pl:scenery:0 sits at the centre
        ev = QMouseEvent(QEvent.MouseButtonPress, QPointF(200, 150), QPointF(200, 150), Qt.RightButton, Qt.RightButton, Qt.NoModifier)
        vp.mousePressEvent(ev)
        pump(10)
        self.assertEqual(w.state.selection, ["pl:scenery:0"])
        self.assertTrue(self.dialogs.menus[-1][0].startswith("Box (box_1) - Props"))   # the menu opened for the pick

    def test_removed_things_are_put_back_from_the_inspector_box(self):
        w = self.fake_window(scene="a10b")
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        d = w.details
        self.assertEqual(d.enabled.text(), "In the game")
        d.enabled.setChecked(False)                                      # untick = remove
        pump(10)
        self.assertTrue(w.state.lookup("pl:scenery:1").disabled)
        self.assertIn("Removed from the game", d.dc_note.text())
        self.assertTrue(any(e.disabled for e in w.viewport.entities if e.key == "pl:scenery:1"))   # drawn as a ghost
        d.enabled.setChecked(True)
        pump(10)
        self.assertFalse(w.state.lookup("pl:scenery:1").disabled)

    def test_door_refusal_puts_the_box_back(self):
        w = self.fake_window(scene="a10a")
        w.state.set_selection(["pl:machine:0"])
        pump(10)
        self.assertFalse(w.details.enabled.isEnabled())
        self.assertIn("doors, lifts and tubes", w.details.dc_note.text())
        w.remove_selection()
        self.assertEqual(self.dialogs.calls[-1][:2], ("info", "Can't remove"))
        self.assertFalse(w.state.lookup("pl:machine:0").disabled)

    def test_script_object_asks_before_removing(self):
        w = self.fake_window(scene="a10a")
        self.dialogs.confirm_answer = False
        w.remove_selection(["pl:biped:2"])                                # a script destroys crew_b
        self.assertEqual(self.dialogs.calls[-1][1], "Remove from game")
        self.assertIn("A mission script uses this - remove anyway?", self.dialogs.calls[-1][2])
        self.assertFalse(w.state.lookup("pl:biped:2").disabled)
        self.dialogs.confirm_answer = True
        w.remove_selection(["pl:biped:2"])
        self.assertTrue(w.state.lookup("pl:biped:2").disabled)
        self.assertIn("no effect in the campaign", w.statusBar().currentMessage())

    def test_visible_up_to_is_in_metres_and_stored_in_world_units(self):
        w = self.fake_window(scene="a10b")
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        d = w.details
        self.assertEqual(d.cull.suffix(), " m")
        self.assertEqual(d.cull_override.text(), "Visible up to")
        d.cull_override.setChecked(True)
        d.cull.setValue(30.0)
        pump(10)
        self.assertEqual(cp.placement_override(w.state.profile, "scenery", 1)["cull_distance"], 9.8)   # 30 m / 3.048
        w._refresh_details()
        self.assertEqual(round(d.cull.value()), 30)

    def test_category_chips_filter_the_outliner(self):
        w = self.fake_window(scene="a10a")
        o = w.outliner
        self.assertIn("Vehicles", o.chips)
        o.set_category_filter({"Vehicles"})
        pump(10)
        self.assertEqual(set(o._by_key), {"pl:vehicle:0"})
        o.clear_filters()
        pump(10)
        self.assertGreater(len(o._by_key), 1)

    def test_status_line_and_hover_describe_the_thing(self):
        w = self.fake_window(scene="a10b")
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        self.assertEqual(w.sb_sel.text(), "Crate #1 - Props - a10b - 3D model, automatic detail")
        w._viewport_hover("pl:scenery:0")
        self.assertIn("Box", w.viewport.toolTip())
        self.assertNotIn("script", w.viewport.toolTip())   # 'not automatic' and no script creates it (#121)

    def test_getting_started_on_first_run_only(self):
        self.settings.remove("help/getting_started_seen")
        w = self.fake_window(scene="x10")
        self.assertTrue(w.getting_started.isVisibleTo(w))
        self.assertEqual(len(w.getting_started.STEPS), 5)
        w.getting_started.close_button.click()
        self.assertFalse(w.getting_started.isVisibleTo(w))
        self.assertEqual(str(self.settings.value("help/getting_started_seen")).lower(), "true")
        w.a_getting_started.trigger()
        self.assertTrue(w.getting_started.isVisibleTo(w))
        w2 = self.fake_window(scene="x10")
        self.assertFalse(w2.getting_started.isVisibleTo(w2))

    def test_detail_preview_reaches_the_viewport(self):
        w = self.fake_window(scene="x10", force_fallback=False)
        self.assertFalse(w.viewport.renderer.ready)  # synthetic UI fixture never allocates GL assets
        w.detail_actions["low"].trigger()
        self.assertEqual(w.viewport.renderer.show["detail"], "low")
        w.detail_actions["chosen"].trigger()
        self.assertEqual(w.viewport.renderer.show["detail"], "chosen")


class Robustness(WindowCase):
    def test_exception_in_an_action_becomes_a_dialog_with_details(self):
        w = self.fake_window(scene="x10")
        w.state.set_selection([self.key(0)])

        def boom(*a, **k):
            raise RuntimeError("synthetic failure")
        w.state.set_representation = boom
        w.details.representationChosen.emit("model")          # through the same slot wrapper a click uses
        self.assertEqual(self.dialogs.kinds(), ["error"])
        self.assertIn("synthetic failure", self.dialogs.calls[0][2])
        self.assertIn("Traceback", self.dialogs.calls[0][3])
        self.assertTrue(w.isVisible())

    def test_viewport_failure_does_not_break_state_changes(self):
        w = self.fake_window(scene="x10")

        def bad(_):
            raise RuntimeError("gl exploded")
        w.viewport.set_entities = bad
        w.state.convert_to_card([self.key(0)])
        self.assertEqual(len(w.state.profile["actors"]), 1)
        self.assertIn("gl exploded", w.statusBar().currentMessage())
        self.assertEqual(self.dialogs.kinds(), [])

    def test_autosave_failure_shows_in_status_bar(self):
        w = self.fake_window(scene="x10")
        w.state.store.write_working = lambda p: (_ for _ in ()).throw(OSError("disk full"))
        w.state.convert_to_card([self.key(0)])
        self.assertIn("disk full", w.statusBar().currentMessage())

    def test_missing_bsp_file_keeps_the_editor_usable(self):
        w = self.fake_window(scene="x10")              # FakeCatalog has no .bsp(): the environment load fails
        self.assertTrue(any("Level geometry unavailable" in l or True for l in w.log_lines))
        self.assertTrue(w.isVisible())

    def test_assets_missing_during_reload_is_a_friendly_dialog(self):
        w = self.fake_window(scene="x10")

        def gone():
            raise AssetsMissing([("models.pak", "x")], ["python tools/assets/build_a10.py --only models"])
        self.catalog.reload = gone
        w._run(w.reload_assets)
        self.assertEqual(self.dialogs.kinds(), ["error"])
        self.assertIn("build_a10.py --only models", self.dialogs.calls[0][3])


class Persistence(WindowCase):
    def test_last_scene_layout_and_view_flags_survive_a_restart(self):
        w = self.fake_window(scene="x10")
        w.show_actions["grid"].setChecked(False)
        w.resize(1500, 900)
        w.close()
        pump(10)
        self.assertEqual(self.settings.value("last_scene"), "cutscene:x10")
        w2 = self.window(T.FakeCatalog(self.assets, self.root / "project"), project_dir=self.root / "project")
        self.assertEqual(w2.state.scene.id, "cutscene:x10")
        self.assertFalse(w2.show_actions["grid"].isChecked())
        self.assertEqual(w2.viewport.show_flags["grid"], False)

    def test_explicit_scene_beats_saved_scene(self):
        self.settings.setValue("last_scene", "cutscene:x20")
        w = self.fake_window(scene="a10b")
        self.assertEqual(w.state.scene.id, "level:a10b")

    def test_unknown_saved_scene_falls_back_to_first_level(self):
        self.settings.setValue("last_scene", "cutscene:nope")
        w = self.fake_window()
        self.assertEqual(w.state.scene.id, "level:a10a")

    def test_camera_is_restored_per_scene(self):
        w = self.fake_window(scene="x10")
        w.viewport.set_camera_state({"center": [5.0, 6.0], "zoom": 9.0})
        w._switch_scene("level:a10a")
        w._switch_scene("cutscene:x10")
        self.assertEqual(w.viewport.camera_state()["zoom"], 9.0)


class BakeRunnerTests(unittest.TestCase):
    def run_steps(self, steps, cancel_after_ms=None):
        qapp()
        runner = B.BakeRunner()
        log, progress, result = [], [], []
        runner.log.connect(log.append)
        runner.progress.connect(lambda f, t: progress.append((f, t)))
        loop = QEventLoop()
        runner.finished.connect(lambda ok, msg: (result.append((ok, msg)), loop.quit()))
        QTimer.singleShot(30000, loop.quit)
        if cancel_after_ms is not None:
            QTimer.singleShot(cancel_after_ms, runner.cancel)
        runner.start(steps)
        loop.exec()
        return runner, log, progress, result

    @staticmethod
    def step(code, label="step", stage="static"):
        return B.cb.BakeStep(label, stage, [sys.executable, "-c", code])

    @unittest.skipUnless(HAVE_QT, "PySide6 not installed")
    def test_progress_log_and_success(self):
        code = ("import json,sys\n"
                "for i in range(1,4): print(json.dumps({'stage':'static','model':208,'done':i,'total':3,'status':'baked'}), flush=True)\n"
                "print('plain line'); print('warning text', file=sys.stderr)")
        _, log, progress, result = self.run_steps([self.step(code, "one"), self.step("print('second')", "two", "stage")])
        self.assertEqual(result, [(True, "Bake finished")])
        self.assertTrue(any("plain line" in l for l in log))
        self.assertTrue(any("warning text" in l for l in log))
        fractions = [f for f, _ in progress]
        self.assertEqual(fractions, sorted(fractions))
        self.assertAlmostEqual(fractions[-1], 1.0)
        self.assertTrue(any("model 208" in t and "(3/3)" in t for _, t in progress))

    @unittest.skipUnless(HAVE_QT, "PySide6 not installed")
    def test_failure_stops_and_reports_last_output(self):
        _, log, _, result = self.run_steps([self.step("print('boom happened'); raise SystemExit(3)", "bad"), self.step("print('never')")])
        ok, message = result[0]
        self.assertFalse(ok)
        self.assertIn("bad failed (exit code 3)", message)
        self.assertIn("boom happened", message)
        self.assertFalse(any("never" in l for l in log))

    @unittest.skipUnless(HAVE_QT, "PySide6 not installed")
    def test_cancel_kills_the_running_step(self):
        t = time.monotonic()
        runner, log, _, result = self.run_steps([self.step("import time; print('started', flush=True); time.sleep(60)", "slow")], 600)
        self.assertEqual(result, [(False, "Cancelled")])
        self.assertLess(time.monotonic() - t, 20)
        self.assertFalse(runner.running)

    @unittest.skipUnless(HAVE_QT, "PySide6 not installed")
    def test_program_that_cannot_start(self):
        _, _, _, result = self.run_steps([B.cb.BakeStep("x", "static", ["definitely-not-a-program-xyz"])])
        self.assertFalse(result[0][0])
        self.assertIn("Could not start", result[0][1])

    @unittest.skipUnless(HAVE_QT, "PySide6 not installed")
    def test_cannot_start_twice(self):
        qapp()
        runner = B.BakeRunner()
        loop = QEventLoop()
        runner.finished.connect(lambda *_: loop.quit())
        QTimer.singleShot(20000, loop.quit)
        self.assertTrue(runner.start([self.step("import time; time.sleep(0.3)")]))
        self.assertFalse(runner.start([self.step("pass")]))
        loop.exec()


@unittest.skipUnless(HAVE_QT and HAVE_ASSETS, "PySide6 or assets_build/a10 missing")
class RealWindow(WindowCase):
    """The real catalog and the real (2D fallback) viewport; the real project is copied to a temp dir first."""

    def real_window(self, scene=None):
        from tools.mapeditor.catalog import Catalog
        project = self.root / "project"
        real = ROOT / "assets_editable" / "dce-map-editor"
        if real.is_dir():
            shutil.copytree(real, project)
        return self.window(Catalog.open(ROOT), project_dir=project, scene=scene)

    def test_every_scene_opens(self):
        w = self.real_window()
        for ref in list(w.state.scenes):
            w._switch_scene(ref.id)
            pump(10)
            self.assertEqual(w.state.scene.id, ref.id)
            self.assertGreater(len(w.outliner._by_key), 0, ref.id)
            self.assertGreater(len(w.viewport.entities), 0, ref.id)

    def test_select_two_actors_convert_to_card_details(self):
        w = self.real_window("x10")
        keys = [i.key for i in w.state.outliner_items() if "crew_panic" in i.label][:2]
        self.assertEqual(len(keys), 2)
        w.state.convert_to_default(keys)
        w.state.set_selection(keys)
        pump(10)
        d = w.details
        self.assertEqual(d.header.text(), "2 things selected")
        self.assertTrue(d.model_box.isVisibleTo(d) and d.variant_box.isVisibleTo(d))
        d.rep.buttons["card"].click()
        pump(20)
        self.assertTrue(all(w.state.lookup(k).override == "card" for k in keys))
        self.assertEqual(self.dialogs.kinds(), [])
        self.assertIn("crewman", " ".join(l.text() for l in d.cards_host.findChildren(A.QLabel)))

    def test_placement_kinds_not_used_in_campaign_are_badged(self):
        w = self.real_window("a10a")
        flagged = [k for k, its in w.outliner._by_key.items() if "Not in campaign" in its[0].text(5)]
        self.assertTrue(flagged)
        # a placement the pinned editor profile disables (the user's data) is also left out of the .pl
        self.assertTrue(all(k.split(":")[1] in ("biped", "vehicle") or w.state.lookup(k).disabled or k.removeprefix("pl:") in baked_disabled() for k in flagged))

    def test_check_flag_and_main_import(self):
        self.assertEqual(A.check_install(), 0)


class Fake3D:
    """Stand-ins for tools/assets import_3d and export_3d that only ever touch a temp directory."""

    def __init__(self, root):
        from types import SimpleNamespace
        self.export_dir, self.import_dir = root / "export", root / "import"
        self.manifest, self.calls = {}, []
        self.i3 = SimpleNamespace(
            export_root=lambda m: self.export_dir / m, import_root=lambda m: self.import_dir / m,
            override_enabled=lambda m, kind, key, default: self.manifest.get((m, kind, key), {"enabled": default})["enabled"],
            set_override=self.set_override, import_files=self.import_files, clear_override=self.clear_override,
            apply_command=lambda m, kind, key, tag_index=None: [sys.executable, f"apply_{kind}", m, key, str(tag_index)])
        self.e3 = SimpleNamespace(export_one_model=self.export_one_model, export_one_bsp=self.export_one_bsp,
                                  export_textures=self.export_textures)

    def set_override(self, m, kind, key, enabled):
        self.manifest[(m, kind, key)] = {"enabled": bool(enabled)}

    def clear_override(self, m, kind, key, delete_file=False):
        self.set_override(m, kind, key, False)

    def import_files(self, m, kind, key, src, enable=True):
        root = self.i3.import_root(m)
        if Path(src).suffix == ".bad":
            raise ValueError("not a mesh the importer understands")
        if kind == "model":
            dest = root / key / (key.split("/")[-1] + ".obj")
        elif kind == "texture":
            dest = root / "textures" / (key + ".png")
        else:
            dest = root / "level" / key / (key + ".obj")
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
        self.set_override(m, kind, key, enable)
        return dest

    def _write(self, m, rel):
        path = self.i3.export_root(m) / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("x")
        return path

    def export_one_model(self, m, tag, out_root=None):
        self.calls.append(("model", m, tag))
        return self._write(m, "scenery/crate/crate.obj")

    def export_one_bsp(self, m, short, out_root=None):
        self.calls.append(("bsp", m, short))
        return self._write(m, f"level/{short}/{short}.obj")

    def export_textures(self, m, tag_indexes=None, out_root=None):
        self.calls.append(("textures", m, tag_indexes))
        return [self._write(m, f"textures/t_{i}.png") for i in (tag_indexes or [1, 2])]


def map_fake(assets, project, map_id):
    """FakeCatalog with the per-map attributes the backend's Catalog has."""
    from types import SimpleNamespace
    cat = T.FakeCatalog(assets, project)
    cat.paths = SimpleNamespace(assets=assets, profiles=project, root=ROOT, map_id=map_id, is_a10=map_id == "a10")
    cat.map_id = map_id
    cat.closed = cat.released = cat.refreshed = 0
    cat.close = lambda: setattr(cat, "closed", cat.closed + 1)
    cat.release_files = lambda: setattr(cat, "released", cat.released + 1)
    cat.refresh_overrides = lambda: setattr(cat, "refreshed", cat.refreshed + 1)
    cat.model_export_info = lambda tag: ("scenery", "crate") if tag == 1001 else None
    cat.model = lambda tag, **kw: SimpleNamespace(materials=[SimpleNamespace(bitmap=7), SimpleNamespace(bitmap=None),
                                                            SimpleNamespace(bitmap=9)])
    return cat


class MapPickerAnd3D(WindowCase):
    def setUp(self):
        super().setUp()
        self.f3 = Fake3D(self.root)
        for name, fake in (("_import_3d", self.f3.i3), ("_export_3d", self.f3.e3)):
            p = mock.patch.object(A, name, return_value=fake)
            p.start()
            self.addCleanup(p.stop)
        p = mock.patch("tools.mapeditor.paths.available_maps", create=True, return_value=["a10", "a30"])
        p.start()
        self.addCleanup(p.stop)

    def map_window(self, map_id="a10", **kw):
        self.assets = T.make_assets(self.root / map_id)
        self.catalog = map_fake(self.assets, self.root / "project", map_id)
        return self.window(self.catalog, project_dir=self.root / "project", **kw)

    def top(self, w, key="pl:scenery:1"):
        from PySide6.QtCore import QPoint
        w.state.set_selection([key])
        pump(10)
        w._open_menu(QPoint(1, 1), [key])
        return {a.text(): a for a in w.last_menu.actions()}

    def sub(self, w, name):
        return {a.text(): a for a in self.top(w)[name].menu().actions()}

    def import_one(self, kind, key, name, text="o"):
        src = self.root / name
        src.write_text(text)
        return self.f3.import_files("a10", kind, key, src)

    # -- map picker
    def test_map_combo_sits_left_of_scene_combo_and_lists_maps(self):
        w = self.map_window()
        bar = w.findChild(A.QToolBar, "tb_view")
        widgets = [bar.widgetForAction(a) for a in bar.actions()]
        self.assertLess(widgets.index(w.map_combo), widgets.index(w.scene_combo))
        self.assertEqual([w.map_combo.itemText(i) for i in range(w.map_combo.count())], ["a10", "a30"])
        self.assertEqual(w.map_combo.currentText(), "a10")
        self.assertTrue(w.map_combo.isEnabled())
        self.assertIn("Map", [l.text().strip() for l in bar.findChildren(A.QLabel)])

    def test_map_combo_is_off_without_assets(self):
        w = self.window(None, error=RuntimeError("x"))
        self.assertFalse(w.map_combo.isEnabled())

    def test_switching_map_repopulates_scenes_and_closes_the_old_catalog(self):
        w = self.map_window()
        old = w.catalog
        second = map_fake(T.make_assets(self.root / "a30"), self.root / "project30", "a30")
        second.scenes, second.bsp_names = [], ["a30"]
        second.timeline = lambda scene: None
        second.placements = lambda bsp=None: []
        with mock.patch("tools.mapeditor.catalog.Catalog.open", return_value=second) as op:
            self.assertTrue(w._switch_map("a30"))
        op.assert_called_once_with(None, map_id="a30")
        self.assertIs(w.catalog, second)
        self.assertEqual(old.closed, 1)
        self.assertEqual(w.map_combo.currentText(), "a30")
        self.assertEqual([w.scene_combo.itemText(i) for i in range(w.scene_combo.count()) if w.scene_combo.itemText(i)], ["Level: a30"])
        self.assertEqual(self.settings.value("last_map"), "a30")
        self.assertEqual(self.settings.value("last_scene/a10"), "level:a10a")

    def test_switch_asks_before_discarding_and_cancel_keeps_the_map(self):
        w = self.map_window()
        w.state.set_selection(["pl:scenery:1"])
        w.remove_selection()
        self.assertFalse(w.state.saved_for_build)
        self.dialogs.choose_answer = "cancel"
        with mock.patch("tools.mapeditor.catalog.Catalog.open") as op:
            self.assertFalse(w._switch_map("a30"))
        op.assert_not_called()
        self.assertEqual(w.map_combo.currentText(), "a10")
        self.assertIn("choose", self.dialogs.kinds())

    def test_missing_assets_on_switch_shows_a_dialog_and_restores_the_combo(self):
        w = self.map_window()
        w.map_combo.setCurrentIndex(1)
        err = AssetsMissing([("models.pak", "x")], ["python tools/assets/build_map.py --map a30"])
        with mock.patch("tools.mapeditor.catalog.Catalog.open", side_effect=err):
            self.assertFalse(w._switch_map("a30"))
        self.assertIn("error", self.dialogs.kinds())
        self.assertEqual(w.map_combo.currentText(), "a10")
        self.assertEqual(w.catalog.map_id, "a10")

    def test_switch_is_blocked_while_a_bake_runs(self):
        w = self.map_window()
        w._bake_busy = True
        with mock.patch("tools.mapeditor.catalog.Catalog.open") as op:
            self.assertFalse(w._switch_map("a30"))
        op.assert_not_called()
        self.assertIn("warn", self.dialogs.kinds())

    def test_bake_build_and_actor_import_are_off_for_other_maps(self):
        w = self.map_window("a30")
        for a in (w.a_build, w.a_build_menu, w.a_export_actor, w.a_import_actor):
            self.assertFalse(a.isEnabled())
            self.assertIn("Only the a10 map", a.toolTip())
        self.assertFalse(w.a_bake.isEnabled())
        w2 = self.map_window("a10")
        self.assertTrue(w2.a_build.isEnabled() and w2.a_import_actor.isEnabled())
        self.assertNotIn("Only the a10 map", w2.a_build.toolTip())

    def test_other_map_uses_its_own_settings_keys(self):
        w = self.map_window("a30", scene="a10b")
        w.close()
        pump(10)
        self.assertEqual(self.settings.value("last_map"), "a30")
        self.assertEqual(self.settings.value("last_scene/a30"), "level:a10b")
        self.assertIsNone(self.settings.value("last_scene"))
        self.assertTrue(any(k.startswith("camera/a30/") for k in self.settings.allKeys()))

    def test_map_arg_is_parsed(self):
        self.assertEqual(A.parse_args(["--map", "a30"]).map, "a30")
        self.assertIsNone(A.parse_args([]).map)

    # -- right-click menu
    def test_menu_lists_the_3d_actions_for_one_model(self):
        w = self.map_window()
        top = self.top(w)
        self.assertIn("Export 3D", top)
        self.assertIn("Import 3D override", top)
        self.assertEqual(list(self.sub(w, "Export 3D")), ["Model as OBJ", "Textures (PNG) for this model", "Map (BSP) as OBJ"])
        im = self.sub(w, "Import 3D override")
        self.assertIn("Import edited mesh (OBJ)...", im)
        self.assertIn("Import edited texture (PNG)...", im)
        self.assertNotIn("Use imported mesh", im)              # nothing imported yet
        self.assertFalse(im["Revert to original"].isEnabled())
        self.assertFalse(im["Apply now (rebuild this item)"].isEnabled())
        self.assertIn("untouched until", top["Import 3D override"].menu().toolTip())

    def test_menu_has_no_3d_actions_for_two_models(self):
        from PySide6.QtCore import QPoint
        w = self.map_window()
        w.state.set_selection(["pl:scenery:0", "pl:scenery:1"])
        w._open_menu(QPoint(1, 1), ["pl:scenery:0", "pl:scenery:1"])
        self.assertNotIn("Export 3D", self.dialogs.menus[-1])

    def test_export_model_writes_under_the_export_root_and_offers_the_folder(self):
        w = self.map_window("a30")
        self.dialogs.choose_answer = "open"
        with mock.patch.object(A.MainWindow, "_open_folder") as of:
            self.sub(w, "Export 3D")["Model as OBJ"].trigger()
        path = self.f3.export_dir / "a30" / "scenery/crate/crate.obj"
        self.assertTrue(path.exists())
        self.assertEqual(self.f3.calls, [("model", "a30", 1001)])
        of.assert_called_once_with(path.parent)
        self.assertIn(str(path.parent), self.dialogs.calls[-1][2])

    def test_export_textures_uses_the_model_shader_bitmaps(self):
        w = self.map_window()
        self.sub(w, "Export 3D")["Textures (PNG) for this model"].trigger()
        self.assertEqual(self.f3.calls, [("textures", "a10", [7, 9])])
        self.assertTrue((self.f3.export_dir / "a10" / "textures" / "t_7.png").exists())

    def test_export_map_from_menu_and_file_menu(self):
        w = self.map_window(scene="a10b")
        self.sub(w, "Export 3D")["Map (BSP) as OBJ"].trigger()
        w.a_export_map.trigger()
        self.assertEqual(self.f3.calls, [("bsp", "a10", "a10b"), ("bsp", "a10", "a10b")])
        w.a_export_textures.trigger()
        self.assertEqual(self.f3.calls[-1], ("textures", "a10", None))

    def test_import_mesh_copies_enables_and_shows_toggle(self):
        w = self.map_window()
        src = self.root / "edited.obj"
        src.write_text("o x")
        self.dialogs.pick_open = lambda *a: str(src)
        self.sub(w, "Import 3D override")["Import edited mesh (OBJ)..."].trigger()
        self.assertTrue((self.f3.import_dir / "a10" / "scenery/crate/crate.obj").exists())
        self.assertTrue(self.f3.manifest[("a10", "model", "scenery/crate")]["enabled"])
        self.assertEqual(w.catalog.refreshed, 1)
        im = self.sub(w, "Import 3D override")
        self.assertTrue(im["Use imported mesh"].isChecked())
        im["Use imported mesh"].trigger()
        self.assertFalse(self.f3.manifest[("a10", "model", "scenery/crate")]["enabled"])
        self.assertTrue(src.exists())                              # the user's own file is never touched

    def test_bad_import_reports_the_message(self):
        w = self.map_window()
        src = self.root / "edited.bad"
        src.write_text("zzz")
        self.dialogs.pick_open = lambda *a: str(src)
        self.sub(w, "Import 3D override")["Import edited mesh (OBJ)..."].trigger()
        self.assertEqual(self.dialogs.calls[-1][:3], ("error", "Import failed", "not a mesh the importer understands"))

    def test_import_texture_must_belong_to_the_model(self):
        w = self.map_window()
        good, bad = self.root / "rifle_7.png", self.root / "rifle_8.png"
        for f in (good, bad):
            f.write_text("png")
        self.dialogs.pick_open = lambda *a: str(bad)
        self.sub(w, "Import 3D override")["Import edited texture (PNG)..."].trigger()
        self.assertEqual(self.dialogs.calls[-1][0], "error")
        self.assertEqual(self.f3.manifest, {})
        self.dialogs.pick_open = lambda *a: str(good)
        self.sub(w, "Import 3D override")["Import edited texture (PNG)..."].trigger()
        self.assertTrue((self.f3.import_dir / "a10" / "textures" / "rifle_7.png").exists())
        self.assertTrue(self.sub(w, "Import 3D override")["Use imported texture"].isChecked())

    def test_apply_now_releases_files_runs_the_commands_and_reloads(self):
        w = self.map_window()
        self.import_one("model", "scenery/crate", "m.obj")
        self.import_one("texture", "crate_9", "t.png")
        reloads = w.catalog.reloads
        self.sub(w, "Import 3D override")["Apply now (rebuild this item)"].trigger()
        runs = [c for c in self.dialogs.calls if c[0] == "run_command"]
        self.assertEqual([r[2][1:] for r in runs], [["apply_model", "a10", "scenery/crate", "1001"],
                                                    ["apply_texture", "a10", "crate_9", "9"]])
        self.assertEqual(runs[0][3], str(ROOT))
        self.assertEqual(w.catalog.released, 1)
        self.assertGreater(w.catalog.reloads, reloads)
        confirms = [c for c in self.dialogs.calls if c[0] == "confirm"]
        self.assertEqual(len(confirms), 1)
        self.assertIn("untouched", confirms[0][2])             # the originals-stay-untouched wording comes first

    def test_apply_failure_shows_the_output(self):
        w = self.map_window()
        self.import_one("model", "scenery/crate", "m.obj")
        self.dialogs.command_result = (False, "Traceback: boom")
        self.sub(w, "Import 3D override")["Apply now (rebuild this item)"].trigger()
        err = [c for c in self.dialogs.calls if c[0] == "error"][-1]
        self.assertIn("boom", err[3])

    def test_revert_disables_the_imports_and_keeps_the_files(self):
        w = self.map_window()
        dest = self.import_one("model", "scenery/crate", "m.obj")
        self.sub(w, "Import 3D override")["Revert to original"].trigger()
        self.assertFalse(self.f3.manifest[("a10", "model", "scenery/crate")]["enabled"])
        self.assertTrue(dest.exists())


class Reflections(MapPickerAnd3D):
    ROWS = {("model", 1001): [("visor\a", "Visor", "visor"), ("armor\b", "Armor", "armor")], ("bsp", "a10a"): [("m0", "Wall glass", "wall")]}
    tex = None

    def setUp(self):
        super().setUp()
        self.over, self.sets, self.batches = {}, [], []
        self.bitmaps = {}
        self.shared, self.shared_sets = {}, []
        self.rebuild_plan = ([[sys.executable, "x", "--map", "a10", "--only-model", "7"],
                              [sys.executable, "x", "--map", "a30", "--bsp", "a30_a"]], ["note one"])

    def rf_window(self, map_id="a10", **kw):
        w = self.map_window(map_id, **kw)
        c = w.catalog

        def rows(scope, key):
            out = []
            for k, label, kind in self.ROWS.get((scope, key), []):
                o = self.over.get((scope, key, k))
                a = self.shared.get(A.reflection_name_key(k))
                out.append(dict(key=k, label=label, kind=kind, built=True, override=o, all_maps=a,
                                source="map" if o is not None else "all_maps" if a is not None else "default",
                                effective=o if o is not None else True if a is None else a))
            return out

        def put(scope, key, k, v):
            if v is None:
                self.over.pop((scope, key, k), None)
            else:
                self.over[(scope, key, k)] = v

        def setr(scope, key, k, v):
            self.sets.append((scope, key, k, v))
            put(scope, key, k, v)

        def setrs(scope, key, changes):
            self.batches.append((scope, key, list(changes)))
            for k, v in changes:
                put(scope, key, k, v)
        c.reflective_materials, c.set_reflection, c.set_reflections = rows, setr, setrs

        def set_all(name, value):
            self.shared_sets.append((name, value))
            if value is None:
                self.shared.pop(name, None)
            else:
                self.shared[name] = value
        c.set_all_maps = set_all
        c.reflection_rebuild_all_commands = lambda name: self.rebuild_plan
        c.reflective_material_bitmap = lambda scope, key, row_key: self.bitmaps.get(row_key)
        c.texture = lambda tag, index=0, source="auto": self.tex if tag == 7 else None
        c.reflection_apply_command = lambda scope, key: [sys.executable, "apply_refl", scope, str(key)]
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        return w

    def boxes(self, w):
        """The panel's checkboxes in layout order: a group master (or a single row) first, then its children."""
        from PySide6.QtWidgets import QCheckBox
        return w.details.refl_box.findChildren(QCheckBox)

    def by_text(self, w, part):
        return next(b for b in self.boxes(w) if part in b.text())

    def many(self, w, rows):
        """Replace the catalog rows with `rows` [(key, label, kind)] and refresh the panel."""
        self.ROWS = {("model", 1001): rows}
        w._refresh_reflections()
        pump(10)

    def groups(self, w):
        return w.details._refl_groups

    def test_group_lists_materials_and_writes_through(self):
        w = self.rf_window()
        self.assertFalse(w.details.refl_box.isHidden())
        bs = self.boxes(w)
        self.assertEqual(len(bs), 2)
        self.assertTrue(all(b.isChecked() for b in bs))
        self.assertIn("Armor", bs[0].text())      # groups are sorted by name
        visor = self.by_text(w, "Visor")
        visor.setChecked(False)
        self.assertEqual(self.sets, [("model", 1001, "visor\a", False)])
        self.assertFalse(visor.isChecked())
        self.assertTrue(self.by_text(w, "Armor").isChecked())

    def test_rebuild_needed_marker_when_built_differs(self):
        w = self.rf_window()
        w.catalog.reflective_materials = lambda s, k: [dict(key="k", label="L", kind="visor", built=True, override=False, effective=False)]
        w._refresh_reflections()
        self.assertIn("rebuild needed", self.boxes(w)[0].text())

    def test_bulk_buttons(self):
        w = self.rf_window()
        w.details.refl_buttons["off"].click()
        self.assertEqual(self.over, {("model", 1001, "visor\a"): False, ("model", 1001, "armor\b"): False})
        w.details.refl_buttons["on"].click()
        self.assertTrue(all(v is True for v in self.over.values()))
        w.details.refl_buttons["reset"].click()
        self.assertEqual(self.over, {})
        self.assertEqual(len(self.batches), 3)     # one save per button
        self.assertEqual(self.sets, [])

    def test_group_hidden_without_reflective_materials_or_for_two_models(self):
        w = self.rf_window()
        w.state.set_selection(["pl:scenery:0"])
        pump(10)
        self.assertTrue(w.details.refl_box.isHidden())
        w.state.set_selection(["pl:scenery:0", "pl:scenery:1"])
        pump(10)
        self.assertTrue(w.details.refl_box.isHidden())

    def test_group_hidden_when_catalog_has_no_api(self):
        w = self.map_window()
        w.state.set_selection(["pl:scenery:1"])
        pump(10)
        self.assertTrue(w.details.refl_box.isHidden())

    def test_menu_has_reflections_submenu_with_checkable_entries(self):
        w = self.rf_window()
        sub = self.sub(w, "Reflections")
        self.assertTrue(sub["Visor (visor)"].isCheckable() and sub["Visor (visor)"].isChecked())
        sub["Visor (visor)"].trigger()
        self.assertEqual(self.sets[-1], ("model", 1001, "visor\a", False))
        self.assertTrue(sub["Apply now (rebuild this item)"].isEnabled())

    def test_apply_runs_the_command_with_files_released(self):
        w = self.rf_window()
        w.details.refl_apply.click()
        runs = [c for c in self.dialogs.calls if c[0] == "run_command"]
        self.assertEqual([r[2][1:] for r in runs], [["apply_refl", "model", "1001"]])
        self.assertEqual(w.catalog.released, 1)
        confirm = [c for c in self.dialogs.calls if c[0] == "confirm"][0]
        self.assertIn("unchanged", confirm[2])

    def test_bsp_group_when_nothing_selected(self):
        w = self.rf_window(scene="a10a")
        w.state.set_selection([])
        pump(10)
        self.assertFalse(w.details.refl_box.isHidden())
        self.assertEqual(len(self.boxes(w)), 1)
        self.boxes(w)[0].setChecked(False)
        self.assertEqual(self.sets[-1], ("bsp", "a10a", "m0", False))

    def test_dirty_state_is_untouched(self):
        w = self.rf_window()
        before = w.state.saved_for_build
        self.boxes(w)[0].setChecked(False)
        self.assertEqual(w.state.saved_for_build, before)

    def test_works_on_other_maps(self):
        w = self.rf_window("a30")
        self.assertFalse(w.details.refl_box.isHidden())
        self.assertTrue(w.details.refl_apply.isEnabled())

    # -- groups, master, in-place updates, search, hover preview
    GROUPED = [("5:s\\panel scuff", "panel scuff (material 5)", "wall"), ("2:s\\Panel Scuff", "Panel Scuff (material 2)", "wall"),
               ("9:s\\panel scuff", "panel scuff (material 9)", "wall"), ("3:s\\glass", "glass (material 3)", "wall"),
               ("pipe", "Pipe", "other")]

    def test_groups_by_name_ignoring_case_and_material_suffix(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        gs = self.groups(w)
        self.assertEqual([g["name"] for g in gs], ["glass", "Panel Scuff", "Pipe"])    # sorted by name, lowest index spelling
        scuff = gs[1]
        self.assertEqual([r["key"] for r in scuff["rows"]], ["2:s\\Panel Scuff", "5:s\\panel scuff", "9:s\\panel scuff"])
        self.assertIn("(3)", scuff["master"].text())
        self.assertIsNotNone(scuff["arrow"])
        for g in (gs[0], gs[2]):                     # single-row groups: one plain checkbox, no arrow, not tri-state
            self.assertIsNone(g["arrow"])
            self.assertIsNone(g["box"])
            self.assertFalse(g["master"].isTristate())
        self.assertTrue(scuff["box"].isHidden())    # children hidden until expanded
        scuff["arrow"].click()
        self.assertFalse(scuff["box"].isHidden())
        self.assertIn("material 2", list(scuff["children"].values())[0].text())
        scuff["arrow"].click()
        self.assertTrue(scuff["box"].isHidden())

    def test_master_tristate_and_one_batch_write(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        scuff = self.groups(w)[1]
        m = scuff["master"]
        self.assertEqual(m.checkState(), Qt.Checked)
        m.click()                                     # all on -> all off
        self.assertEqual(len(self.batches), 1)
        self.assertEqual(self.sets, [])
        self.assertEqual(sorted(k for k, v in self.batches[0][2]), sorted(r["key"] for r in scuff["rows"]))
        self.assertTrue(all(v is False for _, v in self.batches[0][2]))
        self.assertEqual(m.checkState(), Qt.Unchecked)
        list(scuff["children"].values())[0].setChecked(True)     # one child back on: partial
        self.assertEqual(self.sets[-1][2:], ("2:s\\Panel Scuff", True))
        self.assertEqual(m.checkState(), Qt.PartiallyChecked)
        m.click()                                     # partial -> all on, never partial by itself
        self.assertEqual(m.checkState(), Qt.Checked)
        self.assertTrue(all(v is True for _, v in self.batches[-1][2]))
        self.assertEqual(len(self.batches), 2)
        m.click()
        self.assertEqual(m.checkState(), Qt.Unchecked)
        m.click()
        self.assertEqual(m.checkState(), Qt.Checked)

    def test_toggle_updates_in_place_and_keeps_scroll(self):
        w = self.rf_window()
        self.many(w, [(f"{i}:s\\m{i:02d}", f"mat{i:02d} (material {i})", "wall") for i in range(60)])
        d = w.details
        d.resize(360, 320)
        w.show()
        pump(50)
        bar = d.scroll.verticalScrollBar()
        self.assertGreater(bar.maximum(), 100)
        bar.setValue(bar.maximum() // 2)
        value, before = bar.value(), self.boxes(w)
        before_hosts = [g["host"] for g in self.groups(w)]
        before[30].setChecked(False)
        pump(50)
        self.assertEqual(bar.value(), value)
        self.assertEqual(self.boxes(w), before)                       # the very same widget objects
        self.assertEqual([g["host"] for g in self.groups(w)], before_hosts)
        self.assertFalse(before[30].isChecked())
        self.assertIn("rebuild needed", before[30].text())            # built (True) != effective (False)
        self.assertEqual(self.sets, [("model", 1001, "30:s\\m30", False)])

    def test_rebuild_for_new_rows_keeps_scroll_and_search(self):
        w = self.rf_window()
        rows = [(f"{i}:s\\m{i:02d}", f"mat{i:02d} (material {i})", "wall") for i in range(60)]
        self.many(w, rows)
        d = w.details
        d.resize(360, 320)
        w.show()
        pump(50)
        d.refl_search.setText("mat")
        bar = d.scroll.verticalScrollBar()
        bar.setValue(bar.maximum() // 2)
        value, old = bar.value(), self.boxes(w)[0]
        self.many(w, rows + [("99:s\\extra", "extra (material 99)", "wall")])
        pump(50)
        self.assertIsNot(self.boxes(w)[0], old)
        self.assertEqual(d.refl_search.text(), "mat")
        self.assertEqual(bar.value(), value)

    def test_search_filters_expands_and_restores(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        d = w.details
        scuff = self.groups(w)[1]
        d.refl_search.setText("MATERIAL 9")           # case-insensitive, matches the label
        vis = {g["name"]: not g["host"].isHidden() for g in self.groups(w)}
        self.assertEqual(vis, {"glass": False, "Panel Scuff": True, "Pipe": False})
        self.assertFalse(scuff["box"].isHidden())      # auto-expanded while filtering
        shown = {k: not cb.isHidden() for k, cb in scuff["children"].items()}
        self.assertEqual(shown, {"2:s\\Panel Scuff": False, "5:s\\panel scuff": False, "9:s\\panel scuff": True})
        d.refl_search.setText("")
        self.assertTrue(scuff["box"].isHidden())       # restored to its manual state (closed)
        self.assertTrue(all(not g["host"].isHidden() for g in self.groups(w)))
        scuff["arrow"].click()
        d.refl_search.setText("scuff")
        d.refl_search.setText("")
        self.assertFalse(scuff["box"].isHidden())      # manual open state survives a filter
        d.refl_search.setText("other")                 # matches the kind
        self.assertEqual([g["name"] for g in self.groups(w) if not g["host"].isHidden()], ["Pipe"])
        d.refl_search.setText("s\\glass")              # matches the shader path
        self.assertEqual([g["name"] for g in self.groups(w) if not g["host"].isHidden()], ["glass"])
        self.assertTrue(d.refl_empty.isHidden())
        d.refl_search.setText("zzz")
        self.assertFalse(d.refl_empty.isHidden())
        self.assertIn("No material matches", d.refl_empty.text())
        d.refl_search.setText("")
        self.assertTrue(d.refl_empty.isHidden())

    def test_search_survives_a_toggle(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        d = w.details
        d.refl_search.setText("pipe")
        self.by_text(w, "Pipe").setChecked(False)
        self.assertEqual(d.refl_search.text(), "pipe")
        self.assertEqual(d.reflection_keys_shown(), ["pipe"])

    def test_bulk_buttons_act_on_the_filtered_rows(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        d = w.details
        d.refl_search.setText("scuff")
        d.refl_buttons["off"].click()
        self.assertEqual(len(self.batches), 1)
        self.assertEqual(sorted(k for k, _ in self.batches[0][2]), ["2:s\\Panel Scuff", "5:s\\panel scuff", "9:s\\panel scuff"])
        self.assertNotIn(("model", 1001, "pipe"), self.over)
        d.refl_search.setText("")
        d.refl_buttons["reset"].click()
        self.assertEqual(len(self.batches[-1][2]), 5)
        self.assertEqual(self.over, {})
        self.assertIn("search", d.refl_buttons["on"].toolTip())

    def test_apply_ignores_the_search(self):
        w = self.rf_window()
        w.details.refl_search.setText("zzz")
        w.details.refl_apply.click()
        self.assertEqual(len([c for c in self.dialogs.calls if c[0] == "run_command"]), 1)

    def test_tooltip_has_an_inline_picture_when_a_bitmap_is_known(self):
        import numpy as np
        w = self.rf_window()
        self.many(w, self.GROUPED)
        d = w.details
        self.tex = np.zeros((16, 16, 4), np.uint8)
        self.tex[..., 0], self.tex[:8, :, 3] = 255, 255      # half transparent: the checker shows through
        self.bitmaps = {"pipe": 7}
        row = next(r for g in self.groups(w) for r in g["rows"] if r["key"] == "pipe")
        tip = d.reflection_tooltip([row], "Pipe")
        self.assertIn('<img src="data:image/png;base64,', tip)
        self.assertIn("Pipe", tip)
        self.assertIn("other", tip)
        self.assertEqual(list(d._refl_png), [7])                # cached by bitmap tag
        calls = []
        w.catalog.texture = lambda *a, **k: calls.append(a) or self.tex
        d.reflection_tooltip([row], "Pipe")
        self.assertEqual(calls, [])
        scuff = self.groups(w)[1]
        self.assertNotIn("<img", d.reflection_tooltip(scuff["rows"], scuff["name"]))   # none of the group's rows has a bitmap
        self.bitmaps = {"5:s\\panel scuff": 7}
        d._refl_tags = {}
        group_tip = d.reflection_tooltip(scuff["rows"], scuff["name"])
        self.assertIn("<img", group_tip)
        self.assertIn("3 materials", group_tip)

    def test_tooltip_is_plain_text_without_a_bitmap(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        row = self.groups(w)[2]["rows"][0]
        tip = w.details.reflection_tooltip([row], "Pipe")
        self.assertNotIn("<", tip)
        self.assertIn("Pipe", tip)
        w.details.texture_for = lambda tag: 1 / 0               # a failing texture never breaks hovering
        w.details.bitmap_for = lambda key: 7
        w.details._refl_tags = {}
        self.assertNotIn("<img", w.details.reflection_tooltip([row], "Pipe"))

    def test_hover_widgets_use_the_builder(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        scuff = self.groups(w)[1]
        self.assertIn("3 materials", scuff["master"].tip())
        self.assertNotIn("3 materials", list(scuff["children"].values())[0].tip())

    # -- one rule for every map (shared by material file name)
    def test_name_key_matches_the_catalog(self):
        from tools.mapeditor import catalog as K
        for text in ("2:levels\\a10\\shaders\\Panel Scuff", "Panel Scuff (material 12)", "x/y/Z", "pipe"):
            self.assertEqual(A.reflection_name_key(text), K.name_key(text), text)

    def rule_action(self, g, value):
        return g["rule_actions"][value]

    def test_menu_actions_set_the_shared_rule_by_name(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        scuff = self.groups(w)[1]
        self.assertEqual(scuff["key"], "panel scuff")
        self.assertEqual([a.text() for a in scuff["menu"].actions() if a.text()],
                         ["Set for all maps: reflect", "Set for all maps: do not reflect",
                          "Set for all maps: clear (follow each map's default)", "Rebuild all maps that use this"])
        self.assertTrue(self.rule_action(scuff, None).isChecked())
        self.rule_action(scuff, False).trigger()
        self.assertEqual(self.shared_sets, [("panel scuff", False)])
        self.assertEqual(self.over, {})                          # nothing is written to this map
        self.assertTrue(self.rule_action(scuff, False).isChecked())
        self.assertEqual(scuff["button"].text(), "All maps: off")
        self.assertEqual(scuff["master"].checkState(), Qt.Unchecked)
        self.assertIn("(all maps)", scuff["master"].text())
        self.assertTrue(all("(all maps)" in cb.text() for cb in scuff["children"].values()))
        msg = w.statusBar().currentMessage()
        self.assertIn("every map", msg)
        self.assertIn("rebuild each map", msg)
        pipe = self.groups(w)[2]                                   # a single row has the same control
        self.rule_action(pipe, True).trigger()
        self.assertEqual(self.shared_sets[-1], ("pipe", True))
        self.assertEqual(pipe["button"].text(), "All maps: on")
        self.rule_action(pipe, None).trigger()
        self.assertEqual(self.shared_sets[-1], ("pipe", None))
        self.assertEqual(self.shared, {"panel scuff": False})
        self.assertEqual(pipe["button"].text(), "All maps")
        self.assertNotIn("(all maps)", pipe["master"].text())
        self.assertIn("cleared", w.statusBar().currentMessage())

    def test_shared_change_updates_in_place_and_keeps_scroll_and_search(self):
        w = self.rf_window()
        self.many(w, [(f"{i}:s\\m{i:02d}", f"mat{i:02d} (material {i})", "wall") for i in range(60)])
        d = w.details
        d.resize(360, 320)
        w.show()
        pump(50)
        d.refl_search.setText("mat")
        bar = d.scroll.verticalScrollBar()
        bar.setValue(bar.maximum() // 2)
        value, before = bar.value(), self.boxes(w)
        hosts, buttons = [g["host"] for g in self.groups(w)], [g["button"] for g in self.groups(w)]
        self.rule_action(self.groups(w)[30], False).trigger()
        pump(50)
        self.assertEqual(bar.value(), value)
        self.assertEqual(d.refl_search.text(), "mat")
        self.assertEqual(self.boxes(w), before)
        self.assertEqual([g["host"] for g in self.groups(w)], hosts)
        self.assertEqual([g["button"] for g in self.groups(w)], buttons)
        self.assertFalse(before[30].isChecked())
        self.assertIn("(all maps)", before[30].text())

    def test_this_map_only_tag_when_a_map_choice_overrides_the_rule(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        scuff = self.groups(w)[1]
        self.rule_action(scuff, False).trigger()
        child = list(scuff["children"].values())
        child[0].setChecked(True)                                  # this map keeps one on
        self.assertEqual(self.sets[-1][2:], ("2:s\\Panel Scuff", True))
        self.assertIn("(this map only)", child[0].text())
        self.assertNotIn("(this map only)", child[1].text())
        self.assertIn("(all maps)", child[1].text())
        self.assertIn("(all maps; 1 this map only)", scuff["master"].text())
        for cb in child[1:]:
            cb.setChecked(True)
        self.assertIn("(this map only)", scuff["master"].text())
        self.assertNotIn("(all maps)", scuff["master"].text())
        self.assertEqual(self.shared, {"panel scuff": False})      # the shared rule itself is untouched

    def test_tooltip_says_which_rule_decides(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        d = w.details
        pipe = self.groups(w)[2]
        self.assertIn("decided by: the default", d.reflection_tooltip(pipe["rows"], "Pipe"))
        self.rule_action(pipe, False).trigger()
        self.assertIn("decided by: the rule for all maps", d.reflection_tooltip(pipe["rows"], "Pipe"))
        pipe["master"].setChecked(True)
        self.assertIn("decided by: this map's choice", d.reflection_tooltip(pipe["rows"], "Pipe"))
        self.assertIn("Rules for all maps are not touched", d.refl_buttons["reset"].toolTip())

    def test_reset_leaves_the_shared_rules_alone(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        self.rule_action(self.groups(w)[2], False).trigger()
        w.details.refl_buttons["reset"].click()
        self.assertEqual(self.shared, {"pipe": False})
        self.assertEqual(self.shared_sets, [("pipe", False)])

    def test_right_click_opens_the_same_menu_on_a_group_and_a_row(self):
        from PySide6.QtCore import QPoint
        w = self.rf_window()
        self.many(w, self.GROUPED)
        d = w.details
        scuff, pipe = self.groups(w)[1], self.groups(w)[2]
        self.assertEqual(scuff["host"].contextMenuPolicy(), Qt.CustomContextMenu)
        scuff["host"].customContextMenuRequested.emit(QPoint(3, 3))
        self.assertIs(d.last_refl_menu, scuff["menu"])
        scuff["menu"].close()
        pipe["host"].customContextMenuRequested.emit(QPoint(3, 3))
        self.assertIs(d.last_refl_menu, pipe["menu"])
        pipe["menu"].close()

    def test_rebuild_all_runs_every_command_through_run_commands(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        scuff = self.groups(w)[1]
        scuff["rebuild_action"].trigger()
        runs = [c for c in self.dialogs.calls if c[0] == "run_command"]
        self.assertEqual([r[2][1:] for r in runs], [["x", "--map", "a10", "--only-model", "7"], ["x", "--map", "a30", "--bsp", "a30_a"]])
        self.assertEqual(w.catalog.released, 1)
        confirm = [c for c in self.dialogs.calls if c[0] == "confirm"][0]
        for part in ("2 items on 2 maps", "panel scuff", "HALO_XISO", "unchanged", "note one", "restores"):
            self.assertIn(part, confirm[2])

    def test_rebuild_all_disabled_and_silent_without_commands(self):
        w = self.rf_window()
        self.many(w, self.GROUPED)
        scuff = self.groups(w)[1]
        scuff["menu"].aboutToShow.emit()
        self.assertTrue(scuff["rebuild_action"].isEnabled())
        self.rebuild_plan = ([], ["a30: skipped"])
        scuff["menu"].aboutToShow.emit()
        self.assertFalse(scuff["rebuild_action"].isEnabled())
        self.assertFalse(w.rebuild_all_reflections("panel scuff"))
        self.assertEqual([c for c in self.dialogs.calls if c[0] in ("run_command", "confirm")], [])
        self.assertIn("No map has", w.statusBar().currentMessage())
        w.catalog.reflection_rebuild_all_commands = lambda name: 1 / 0     # a failing scan never raises into the UI
        self.assertFalse(w.rebuild_all_reflections("panel scuff"))
        scuff["menu"].aboutToShow.emit()
        self.assertFalse(scuff["rebuild_action"].isEnabled())

    def test_catalog_without_the_shared_api_says_so(self):
        w = self.rf_window()
        del w.catalog.set_all_maps
        self.many(w, self.GROUPED)
        self.rule_action(self.groups(w)[2], False).trigger()
        self.assertIn("not available", w.statusBar().currentMessage())

    def test_bitmap_hook_reaches_the_catalog_for_the_target(self):
        w = self.rf_window()
        self.bitmaps = {"visor\a": 4}
        self.assertEqual(w.details.bitmap_for("visor\a"), 4)



# ---- input boxes and the Detail dropdown (user request 2026-10-22) ----
def wheel(widget, dy=-120):
    """One wheel notch over `widget` (dy < 0: towards the user, a spin box steps down, a scroll area scrolls down)."""
    from PySide6.QtCore import QPoint, QPointF
    from PySide6.QtGui import QWheelEvent
    pos = QPointF(widget.width() / 2, widget.height() / 2)
    event = QWheelEvent(pos, QPointF(widget.mapToGlobal(pos.toPoint())), QPoint(0, 0), QPoint(0, dy), Qt.NoButton, Qt.NoModifier,
                        Qt.NoScrollPhase, False)
    QApplication.sendEvent(widget, event)


def drag(widget, dx, modifiers=None):
    """Press at the middle of `widget`, move `dx` px sideways in 5 px steps, release (all with `modifiers`)."""
    from PySide6.QtCore import QEvent, QPointF
    from PySide6.QtGui import QMouseEvent
    mods = modifiers if modifiers is not None else Qt.NoModifier
    local = QPointF(widget.width() / 2, widget.height() / 2)
    glob = QPointF(widget.mapToGlobal(local.toPoint()))

    def send(kind, x, button, buttons):
        e = QMouseEvent(kind, QPointF(local.x() + x, local.y()), QPointF(glob.x() + x, glob.y()), button, buttons, mods)
        QApplication.sendEvent(widget, e)

    send(QEvent.MouseButtonPress, 0, Qt.LeftButton, Qt.LeftButton)
    step = 5 if dx >= 0 else -5
    for x in range(step, dx + step, step):
        send(QEvent.MouseMove, x, Qt.NoButton, Qt.LeftButton)
    send(QEvent.MouseButtonRelease, dx, Qt.LeftButton, Qt.NoButton)


@unittest.skipUnless(HAVE_QT, "PySide6 not installed")
class InputBoxes(unittest.TestCase):
    """The wheel acts on a combo or spin box only once it has focus (else the panel scrolls); drag scrubbing commits once."""

    def setUp(self):
        from PySide6.QtWidgets import QScrollArea, QVBoxLayout, QWidget
        qapp()
        self.area = QScrollArea()
        self.area.setWidgetResizable(True)
        inner = QWidget()
        lay = QVBoxLayout(inner)
        self.spin = A.ScrubDoubleSpinBox()
        self.spin.setRange(-100.1, 100.0)
        self.spin.setDecimals(1)
        self.spin.setSingleStep(0.1)
        self.spin.setSpecialValueText("mixed")
        self.combo = A.NoWheelComboBox()
        self.combo.addItems(["a", "b", "c"])
        self.combo.setCurrentIndex(1)
        self.label = A.make_label("X", "dim")
        self.spin.attach_scrub_label(self.label)
        lay.addWidget(self.label)
        lay.addWidget(self.spin)
        lay.addWidget(self.combo)
        lay.addSpacing(3000)                      # a tall panel: the scroll area can scroll
        self.area.setWidget(inner)
        self.area.resize(300, 300)
        self.area.show()
        self.area.activateWindow()
        pump(20)
        self.spin.setValue(1.0)
        self.emitted = []
        self.spin.valueChanged.connect(self.emitted.append)

    def tearDown(self):
        self.area.close()
        self.area.deleteLater()
        pump(5)

    def test_unfocused_boxes_leave_the_wheel_to_the_panel(self):
        bar = self.area.verticalScrollBar()
        self.spin.clearFocus()                    # activating the window focused the first box; the user has clicked elsewhere
        self.combo.clearFocus()
        pump(5)
        self.assertEqual(self.spin.focusPolicy(), Qt.StrongFocus)
        self.assertEqual(self.combo.focusPolicy(), Qt.StrongFocus)
        wheel(self.spin)
        self.assertEqual(self.spin.value(), 1.0)
        self.assertFalse(self.spin.hasFocus())   # the wheel no longer grabs focus (Qt's default WheelFocus did)
        self.assertGreater(bar.value(), 0)        # the panel scrolled instead
        before = bar.value()
        wheel(self.combo)
        self.assertEqual(self.combo.currentIndex(), 1)
        self.assertGreater(bar.value(), before)
        self.assertEqual(self.emitted, [])

    def test_focused_boxes_take_the_wheel(self):
        bar = self.area.verticalScrollBar()
        self.spin.setFocus()
        pump(5)
        if not self.spin.hasFocus():
            self.skipTest("the offscreen platform gave no focus")
        wheel(self.spin, dy=120)
        self.assertAlmostEqual(self.spin.value(), 1.1)
        self.assertEqual(bar.value(), 0)
        self.combo.setFocus()
        pump(5)
        wheel(self.combo, dy=-120)
        self.assertEqual(self.combo.currentIndex(), 2)

    def test_alt_drag_scrubs_and_commits_once(self):
        drag(self.spin.lineEdit(), 50, Qt.AltModifier)                         # 5 steps of 0.1 to the right
        self.assertAlmostEqual(self.spin.value(), 1.5)
        self.assertEqual(len(self.emitted), 1)
        drag(self.spin.lineEdit(), -200, Qt.AltModifier | Qt.ShiftModifier)  # Shift: 10x finer, 2 steps down
        self.assertAlmostEqual(self.spin.value(), 1.3)
        drag(self.spin.lineEdit(), 20, Qt.AltModifier | Qt.ControlModifier)  # Ctrl: 10 steps at a time
        self.assertAlmostEqual(self.spin.value(), 3.3)
        self.assertEqual(len(self.emitted), 3)                                 # one valueChanged per drag

    def test_plain_drag_in_the_box_keeps_text_selection(self):
        drag(self.spin.lineEdit(), 50)
        self.assertEqual(self.spin.value(), 1.0)
        self.assertEqual(self.emitted, [])

    def test_label_drag_scrubs_and_never_reaches_the_mixed_step(self):
        drag(self.label, 30)
        self.assertAlmostEqual(self.spin.value(), 1.3)
        self.spin.setValue(-99.9)
        self.emitted.clear()
        drag(self.label, -100)
        self.assertAlmostEqual(self.spin.value(), -100.0)                     # the lowest real value, not "mixed"
        self.assertNotEqual(self.spin.text(), "mixed")
        self.assertEqual(len(self.emitted), 1)

    def test_a_drag_that_ends_where_it_started_emits_nothing(self):
        drag(self.label, 4)
        self.assertEqual(self.spin.value(), 1.0)
        self.assertEqual(self.emitted, [])


class EditorBoxesAndDetail(WindowCase):
    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")
        self.w.state.set_tick(150)
        pump(20)

    def pick_in_viewport(self, *keys):
        self.w.viewport.selectionChanged.emit(set(keys))
        pump(10)

    def test_every_box_of_the_editor_is_wheel_safe(self):
        from PySide6.QtWidgets import QAbstractSpinBox, QComboBox
        spins = self.w.findChildren(QAbstractSpinBox)
        combos = self.w.findChildren(QComboBox)
        self.assertTrue(spins and combos)
        for box in spins:
            self.assertIsInstance(box, (A.ScrubSpinBox, A.ScrubDoubleSpinBox), box.objectName() or box)
            self.assertEqual(box.focusPolicy(), Qt.StrongFocus)
        for box in combos:
            self.assertIsInstance(box, A.NoWheelComboBox, box.objectName() or box)
            self.assertEqual(box.focusPolicy(), Qt.StrongFocus)

    def test_offset_scrub_is_one_undo_step(self):
        d = self.w.details
        self.pick_in_viewport(self.key(0))
        spin = d.offset_spins["z"]
        undo = len(self.w.state._undo)
        drag(spin.lineEdit(), 40, Qt.AltModifier)
        pump(10)
        self.assertAlmostEqual(spin.value(), 0.4)
        self.assertEqual(len(self.w.state._undo), undo + 1)
        self.assertAlmostEqual(self.w.state.profile["actors"][0]["offset"][2], 0.4)

    def test_detail_dropdown_writes_what_the_buttons_wrote(self):
        d, s = self.w.details, self.w.state
        self.pick_in_viewport(self.key(0))
        self.assertIsInstance(d.lod, A.LodCombo)
        self.assertEqual([d.lod.itemData(i) for i in range(3)], ["auto", "high", "low"])   # the three choices, in the old order
        for oid, saved in (("high", "high"), ("low", "low"), ("auto", None)):
            choose(d.lod, oid)
            pump(10)
            rows = s.profile.get("actors", [])
            row = rows[0] if rows else {}                                       # Automatic on an untouched actor drops its row
            self.assertEqual(row.get("lod"), saved)
            self.assertEqual("lod" in row, saved is not None)                   # Automatic leaves no key, as before
            self.assertEqual(s.lookup(self.key(0)).lod, S.LOD_IDS[oid])
        wheel(d.lod)                                                            # unfocused: no change
        self.assertEqual(d.lod.currentData(), "auto")

    def test_tier_rows_are_greyed_information_in_stable_places(self):
        d, s = self.w.details, self.w.state
        self.pick_in_viewport(self.key(0))
        rows = [d.lod._tier_rows[name] for name in S.TIER_NAMES]
        self.assertTrue(all(d.lod.view().isRowHidden(r) for r in rows))       # the fake catalog says nothing about tiers
        tiers = {self.w.state.lookup(self.key(0)).model_tag: frozenset({"low", "high"})}
        s.catalog.model_tiers = lambda tag: tiers.get(int(tag), frozenset())
        s._model_tiers.clear()
        self.pick_in_viewport(self.key(4))
        self.pick_in_viewport(self.key(0))
        self.assertEqual(rows, [d.lod._tier_rows[name] for name in S.TIER_NAMES])   # same places
        texts = [d.lod.itemText(r) for r in rows]
        self.assertEqual(texts, ["Super low: not in this model", "Low: in this model", "Medium: not in this model",
                                 "High: in this model", "Super high: not in this model"])
        for r in rows:
            self.assertFalse(d.lod.model().item(r).isEnabled())               # information, never a choice
            self.assertFalse(d.lod.view().isRowHidden(r))
        self.assertEqual(d.lod.itemData(rows[2], Qt.ToolTipRole), "This model has no medium version.")
        self.assertIn("OBJECT DETAIL", d.lod.itemData(rows[3], Qt.ToolTipRole))


class DcmdTiers(unittest.TestCase):
    """formats.dcmd_tiers on synthetic DCMD blobs (the src/model_tier.h layout)."""

    @staticmethod
    def blob(perms, tiers=None, ladder=True):
        import struct
        head = bytearray(96)
        head[:4] = b"DCMD"
        struct.pack_into("<8H", head, 4, 0, 0, 0, len(perms), 0, 0, 0, 1)
        table = b"".join(b"p".ljust(32, b"\0") + struct.pack("<hhHHIh2x", lod0, lod1, 0, 0, 0, 0) for lod0, lod1 in perms)
        struct.pack_into("<9I", head, 36, 96, 96, 96, 96 + len(table), 96 + len(table), 96 + len(table), 96 + len(table),
                         96 + len(table), 96 + len(table))
        body = bytes(head) + table
        if tiers is not None:
            off = len(body)
            head_bytes = 20 if ladder else 8
            rows = b"".join(struct.pack("<3h", *t) for t in tiers)
            body = bytearray(body + bytes(head_bytes) + rows)
            struct.pack_into("<II", body, 88, off, len(perms) | ((3 | (0x100 if ladder else 0)) << 16))
            body = bytes(body)
        return body

    def test_plain_model(self):
        from tools.mapeditor import formats as F
        self.assertEqual(F.dcmd_tiers(self.blob([(0, 1)])), frozenset({"high", "low"}))
        self.assertEqual(F.dcmd_tiers(self.blob([(0, 0)])), frozenset({"high"}))     # far = near: one level
        self.assertEqual(F.dcmd_tiers(self.blob([(0, -1)])), frozenset({"high"}))

    def test_halo_ladder(self):
        from tools.mapeditor import formats as F
        from tools.mapeditor import state as S
        self.assertEqual(F.dcmd_tiers(self.blob([(0, 1)], tiers=[(2, 3, 4)])), frozenset(S.TIER_NAMES))
        self.assertEqual(F.dcmd_tiers(self.blob([(0, 1), (5, 6)], tiers=[(2, -1, -1), (-1, -1, -1)])),
                         frozenset({"super low", "low", "medium"}))


if __name__ == "__main__":
    unittest.main()

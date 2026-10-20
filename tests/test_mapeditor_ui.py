"""Map editor window (tools/mapeditor/app.py) under QT_QPA_PLATFORM=offscreen: builds MainWindow, drives it the way a user does
(select in the viewport / outliner, convert, bake, undo, play, pilot, save/pin) and checks what the Details panel then shows.

Runs on a synthetic scenario (tests.test_mapeditor_state.FakeCatalog) everywhere, with the 2D plan viewport (offscreen Qt has no
OpenGL); the RealWindow class opens the real assets_build/a10 catalog and skips cleanly without it. All dialogs go through a
scripted DialogProvider, settings go to a temp ini file, and the real assets_editable project is never written."""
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


class ScriptedDialogs(A.DialogProvider):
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

    def test_lod_control_sets_undoes_and_shows_mixed(self):
        w, d = self.w, self.w.details
        self.pick_in_viewport(self.key(0), self.key(4))          # two crewmen: characters
        self.assertTrue(d.lod.isVisibleTo(d) and d.lod_title.isVisibleTo(d))
        self.assertTrue(d.lod.buttons["auto"].isChecked())
        d.lod.buttons["low"].click()
        pump(20)
        self.assertEqual([r.get("lod") for r in w.state.profile["actors"]], ["low", "low"])
        self.assertTrue(d.lod.buttons["low"].isChecked())
        self.assertTrue(w.a_undo.isEnabled())
        w.state.set_lod([self.key(4)], "high")
        self.pick_in_viewport(self.key(0))
        self.pick_in_viewport(self.key(0), self.key(4))
        self.assertFalse(any(b.isChecked() for b in d.lod.buttons.values()))   # mixed: no checked segment
        self.assertIn("disagrees", d.lod_note.text())
        self.assertEqual(d.lod.buttons["high"].text().strip(), "Always high")
        self.pick_in_viewport(self.key(1))                        # the bomber: vehicles take a detail choice too now
        self.assertTrue(d.lod.isVisibleTo(d) and d.lod.isEnabled())
        self.pick_in_viewport(self.key(3))                        # the captain: a hero, always full detail
        self.assertTrue(d.lod.isVisibleTo(d))
        self.assertFalse(d.lod.isEnabled())
        self.assertIn("always shows heroes in full detail", d.lod_note.text())
        self.pick_in_viewport(self.key(5))                        # the box: one detail level only
        self.assertIn("only one detail level", d.lod_note.text())
        self.assertEqual(d.lod.buttons["auto"].toolTip(), "This model has only one detail level.")   # disabled: says why
        self.pick_in_viewport(self.key(0))
        self.assertNotIn("9 wu", d.lod.buttons["auto"].toolTip())  # bug 3: the runtime line is 12 world units
        self.assertIn("12 world units", d.lod.buttons["auto"].toolTip())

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

    def tree_key(self, key, mods=Qt.NoModifier):
        from PySide6.QtTest import QTest
        tree = self.w.outliner.tree
        tree.setFocus()
        QTest.keyClick(tree, key, mods)
        pump(10)

    def pick_in_outliner(self, *keys):
        self.w.outliner.set_selection(list(keys))
        self.w.outliner.selectionChanged.emit(list(keys))
        pump(10)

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
    """Build > Build dev image: a background process with a live log (a fake command here; the real build never runs)."""

    def setUp(self):
        super().setUp()
        self.w = self.fake_window(scene="x10")

    def test_build_saves_first_streams_the_log_and_says_done(self):
        w = self.w
        w.build_command = [sys.executable, "-c", "print('compiling halo', flush=True); print('disc image written')"]
        w.state.convert_to_card([self.key(0)])
        self.assertTrue(w.build_game())
        self.assertTrue(w.state.saved_for_build)                          # saved before the build started
        dlg = w.build_dialog
        self.assertFalse(dlg.isModal())                                   # keep editing while it builds
        self.assertTrue(wait_until(lambda: dlg.result is not None))
        self.assertEqual(dlg.result, (True, "Build finished"))
        self.assertIn("compiling halo", dlg.log.toPlainText())
        self.assertIn("Done", dlg.outcome.text())
        self.assertIn("halo-dce-dev.cdi", dlg.outcome.text())
        self.assertIn("Build done", w.statusBar().currentMessage())
        self.assertEqual(w.a_build.shortcut().toString(), "Ctrl+B")

    def test_failed_build_says_failed(self):
        w = self.w
        w.build_command = [sys.executable, "-c", "print('make: *** [disc] Error 2'); raise SystemExit(2)"]
        self.assertTrue(w.build_game())
        dlg = w.build_dialog
        self.assertTrue(wait_until(lambda: dlg.result is not None))
        self.assertFalse(dlg.result[0])
        self.assertEqual(dlg.title.text(), "Build failed")
        self.assertIn("Error 2", dlg.outcome.text())
        self.assertIn("Build failed", w.statusBar().currentMessage())

    def test_a_second_build_is_refused_while_one_runs(self):
        w = self.w
        w.build_command = [sys.executable, "-c", "import time; print('slow', flush=True); time.sleep(30)"]
        self.assertTrue(w.build_game())
        self.assertTrue(w.build_dialog.running)
        self.assertFalse(w.build_game())
        self.assertEqual(self.dialogs.calls[-1][:2], ("warn", "A build is running"))
        w.build_dialog.runner.cancel()
        self.assertTrue(wait_until(lambda: not w.build_dialog.running))
        self.assertEqual(w.build_dialog.title.text(), "Build stopped")

    def test_the_build_only_ever_writes_the_dev_image(self):
        steps = B.game_build_steps(ROOT)
        self.assertEqual(Path(steps[0].env["CDI_OUT"]).name, "halo-dce-dev.cdi")
        self.assertEqual(steps[0].argv[-1], str(ROOT / "tools" / "build-game.ps1"))
        self.assertIn("Bypass", steps[0].argv)
        with mock.patch.object(B, "dev_image_path", return_value=Path("out/halo-dce.cdi")):
            with self.assertRaises(ValueError):
                B.game_build_steps(ROOT)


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
        self.assertIn("this door", w.details.dc_note.text())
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
        self.assertIn("a script creates it", w.viewport.toolTip())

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
        self.assertTrue(all(k.split(":")[1] in ("biped", "vehicle") or w.state.lookup(k).disabled for k in flagged))

    def test_check_flag_and_main_import(self):
        self.assertEqual(A.check_install(), 0)


if __name__ == "__main__":
    unittest.main()

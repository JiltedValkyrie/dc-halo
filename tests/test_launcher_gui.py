"""launcher/gui_tk.py: the window is built and drawn with a withdrawn root (never shown), every page from the controller's models; the borderless chrome never raises."""
import importlib.util
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
LAUNCHER = ROOT / "launcher"


def load(name, path, register=False):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


controller = load("launcher_controller_gui", LAUNCHER / "controller.py")
gui = load("launcher_gui_tk", LAUNCHER / "gui_tk.py")
fakes = load("launcher_controller_fakes", ROOT / "tests" / "test_launcher_controller.py")


def display():
    try:
        import tkinter
        probe = tkinter.Tk()
        probe.withdraw()
        probe.destroy()
        return True
    except Exception:
        return False


@unittest.skipUnless(display(), "no display or no tkinter")
class Window(unittest.TestCase):
    def make(self, **over):
        L = fakes.make_logic(**over)
        held = {}

        def mk(ui):
            held["c"] = controller.Controller(L, ui, logical=8, clock=lambda t: "21:40")
            return held["c"]
        view = gui.TkView(mk, version_text="v0.62", hidden=True)
        self.addCleanup(view.root.destroy)
        return view, held["c"], L

    def test_every_page_draws_from_its_model(self):
        view, c, L = self.make()
        for page in gui.PAGES:
            view.select_page(page)
            view.root.update()
            self.assertGreater(len(view.pages[page].winfo_children()), 0, page)

    def test_the_build_page_while_building_and_before_the_first_step_line(self):
        view, c, L = self.make()
        c.building = True
        c.progress = {"t0": 1000.0, "step": 4, "total": 9, "label": "Bake the maps", "cores": 6}
        view.select_page("build")
        view.root.update()
        view.keys.pop("sig_build", None)
        c.progress = None
        view.refresh()
        view.root.update()
        c.building = False

    def test_the_log_drawer_opens_and_takes_text(self):
        view, c, L = self.make()
        view.show_log(True)
        view.say("hello\n")
        view.root.update()
        self.assertIn("hello", view.log.get("1.0", "end"))
        view.show_log(False)

    def test_a_dialog_title_has_its_button_words(self):
        for title, (yes, no, danger) in gui.DIALOG_BUTTONS.items():
            self.assertTrue(yes and no, title)
        self.assertEqual(gui.DIALOG_BUTTONS["Stop the build?"], ("Stop", "Keep building", True))


@unittest.skipUnless(display(), "no display or no tkinter")
class Size(unittest.TestCase):
    """2026-11-06 (her report: the window grew wider on every drag step). The first chrome stripped WS_CAPTION / WS_THICKFRAME from the window Tk had wrapped and
    sent HTCAPTION to Windows: Tk kept its old frame sizes (the wrapper was 22 px wider than the Tk window at 150 %), so every size it derived added them.
    Now Tk's own borderless mode (frame 0, what Windows draws) and a drag that only sets a position."""

    def make(self):
        view = gui.TkView(lambda ui: controller.Controller(fakes.make_logic(), ui, logical=8, clock=lambda t: "21:40"), version_text="v0.62", hidden=True)
        self.addCleanup(view.root.destroy)
        return view

    def sizes(self, view):
        view.root.update()
        out = [view.root.winfo_width(), view.root.winfo_height()]
        if view.chrome.ok:
            import ctypes
            from ctypes import wintypes
            rect = wintypes.RECT()
            ctypes.windll.user32.GetWindowRect(view.chrome.hwnd, ctypes.byref(rect))
            out += [rect.right - rect.left, rect.bottom - rect.top]
        return out

    def test_the_size_holds_across_repeated_drag_steps(self):
        view = self.make()
        before = self.sizes(view)
        self.assertEqual(before[:2], list(view.size))
        event = type("E", (), {})()
        for step in range(60):
            event.x_root, event.y_root = 300 + step * 13, 200 + step * 7
            if step == 0:
                view.chrome.press(event)
            view.chrome.motion(event)
            self.assertEqual(self.sizes(view), before, step)

    def test_the_wrapper_is_exactly_the_tk_window(self):
        view = self.make()
        if not view.chrome.ok:
            self.skipTest("native frame (not Windows)")
        w = self.sizes(view)
        self.assertEqual(w[:2], w[2:], "a stale frame offset between Tk and the Windows window is what made the window grow")
        self.assertTrue(view.root.overrideredirect())

    def test_a_changed_size_goes_back_to_the_fixed_size(self):
        view = self.make()
        event = type("E", (), {"widget": view.root, "width": view.size[0] + 22, "height": view.size[1]})()
        view.root.geometry("%dx%d" % (view.size[0] + 22, view.size[1]))
        view._keep_size(event)
        self.assertTrue(view.root.geometry().startswith("%dx%d" % view.size), view.root.geometry())
        other = type("E", (), {"widget": object(), "width": 5, "height": 5})()
        view._keep_size(other)   # a child widget's event never resizes the window
        self.assertTrue(view.root.geometry().startswith("%dx%d" % view.size))

    def test_a_dpi_change_is_not_followed(self):
        # the window keeps its px(W) x px(H) at the scale it was built for: no WM_DPICHANGED path in the code
        text = (LAUNCHER / "gui_tk.py").read_text(encoding="utf-8")
        self.assertNotIn("WM_DPICHANGED", text)
        self.assertNotIn("PostMessageW", text)   # no modal move loop: a drag is geometry("+x+y")
        self.assertNotIn("SendMessageW", text)


class Chrome(unittest.TestCase):
    def test_a_failing_window_handle_keeps_the_native_frame(self):
        class Root:
            def update_idletasks(self): raise RuntimeError("no window")
            def winfo_id(self): raise RuntimeError("no window")
        chrome = gui.Chrome(Root())
        self.assertFalse(chrome.ok)
        event = type("E", (), {"x_root": 5, "y_root": 5})()
        chrome.press(event)
        chrome.motion(event)   # no-ops, never raise

    def test_dark_only_one_palette_with_the_mock_colours(self):
        self.assertEqual((gui.PAL["PAGE"], gui.PAL["ACC"], gui.PAL["ERR"]), ("#15181d", "#8fb8d8", "#e06c6c"))
        self.assertEqual((gui.W, gui.H, gui.RAIL_W), (1000, 600, 180))


class Assets(unittest.TestCase):
    def test_the_title_logo_ships_in_both_scales(self):
        for scale in (100, 150):
            png = LAUNCHER / "assets" / f"logo_title_156_{scale}.png"
            self.assertTrue(png.is_file(), png.name)
            self.assertEqual(png.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
        self.assertLess(sum(p.stat().st_size for p in (LAUNCHER / "assets").iterdir()), 16 * 1024)


if __name__ == "__main__":
    unittest.main()

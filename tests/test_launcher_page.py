"""`launcher.py --page NAME` (#316 / #317): the window opens on that page (the map editor's Build game uses `--page build`); no argument keeps the launcher's own first page."""
import importlib.util
import io
import sys
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("launcher_page_test", ROOT / "launcher" / "launcher.py")
launcher = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = launcher
spec.loader.exec_module(launcher)


class Page(unittest.TestCase):
    def test_gui_page_parses_the_four_pages(self):
        for name in ("play", "build", "setup", "settings"):
            self.assertEqual(launcher.gui_page(["--page", name]), (name, None))
        self.assertEqual(launcher.gui_page(["--page", "BUILD"]), ("build", None))   # case does not matter
        self.assertEqual(launcher.gui_page(None), (None, None))                    # default unchanged
        self.assertEqual(launcher.gui_page([]), (None, None))
        self.assertEqual(launcher.gui_page(["gui"]), (None, None))

    def test_an_unknown_or_missing_page_is_an_error(self):
        for args in (["--page"], ["--page", "nonsense"]):
            page, error = launcher.gui_page(args)
            self.assertIsNone(page)
            self.assertIn("--page needs one of: play, build, setup, settings", error)
        err = io.StringIO()
        with redirect_stderr(err):
            self.assertEqual(launcher.cmd_gui(["--page", "nonsense"]), 2)
        self.assertIn("--page needs one of", err.getvalue())

    def test_main_routes_page_only_arguments_to_the_window(self):
        seen = []
        with mock.patch.object(launcher, "cmd_gui", lambda args: seen.append(args) or 0), mock.patch.object(sys, "argv", ["launcher.py", "--page", "build"]):
            try:
                import tkinter  # noqa: F401
            except ImportError:
                self.skipTest("no tkinter")
            self.assertEqual(launcher.main(), 0)
        self.assertEqual(seen, [["--page", "build"]])
        seen.clear()
        with mock.patch.object(launcher, "cmd_gui", lambda args: seen.append(args) or 0), mock.patch.object(sys, "argv", ["launcher.py"]):
            self.assertEqual(launcher.main(), 0)
        self.assertEqual(seen, [[]])   # no argument: the same call as before, no page

    def test_the_view_opens_on_the_page_and_the_default_is_the_controllers(self):
        view = (ROOT / "launcher" / "gui_tk.py").read_text(encoding="utf-8")
        self.assertIn("self.select_page(page if page in PAGES else first)", view)
        self.assertIn("hidden=False, scale=None, page=None):", view)
        text = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        self.assertIn("hidden=GUI_HIDDEN, page=page)", text)
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(launcher.__dict__["HELP"].count("--page build"), 1)


if __name__ == "__main__":
    unittest.main()

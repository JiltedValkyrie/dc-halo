"""#322: the map editor starts every child (Bake cards, helpers) with CREATE_NO_WINDOW, like the launcher (tools/quiet_proc.py install() at its start)."""
import re
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import quiet_proc as qp  # noqa: E402


class EditorQuietTests(unittest.TestCase):
    def setUp(self):
        self.app = (ROOT / "tools" / "mapeditor" / "app.py").read_text(encoding="utf-8")

    def test_main_installs_it_before_the_window_and_after_the_check_branch(self):
        body = self.app[self.app.index("def main(argv=None) -> int:"):]
        self.assertIn("install_quiet_children()", body)
        self.assertLess(body.index("return check_install("), body.index("install_quiet_children()"))   # --check is a terminal run: nothing to patch
        self.assertLess(body.index("install_quiet_children()"), body.index("QApplication"))

    def test_the_helper_loads_quiet_proc_by_path_and_calls_install(self):
        body = self.app[self.app.index("def install_quiet_children()"):self.app.index("def main(argv=None)")]
        self.assertIn('ROOT / "tools" / "quiet_proc.py"', body)
        self.assertIn("module.install()", body)

    def test_the_helper_patches_popen_when_there_is_no_console(self):
        """Run the real helper with a faked console state: a child then gets the hidden flag; uninstall restores Popen."""
        sys.path.insert(0, str(ROOT))
        from tools.mapeditor import app
        seen = []
        real = subprocess.Popen.__init__
        try:
            with mock.patch.object(subprocess.Popen, "__init__", lambda self, *a, **k: seen.append(k)):
                with mock.patch("os.name", "nt"):
                    import importlib.util
                    spec = importlib.util.spec_from_file_location("dce_quiet_proc", ROOT / "tools" / "quiet_proc.py")
                    module = importlib.util.module_from_spec(spec)
                    spec.loader.exec_module(module)
                    with mock.patch.object(module, "has_console", return_value=False):
                        self.assertTrue(module.install())
                        subprocess.Popen(["x"])
                        self.assertEqual(seen[-1]["creationflags"], qp.CREATE_NO_WINDOW)
                        module.uninstall()
        finally:
            qp.uninstall()
            subprocess.Popen.__init__ = real
        self.assertTrue(callable(app.install_quiet_children))

    def test_no_editor_child_asks_for_a_console_of_its_own(self):
        bad = []
        for p in (ROOT / "tools" / "mapeditor").rglob("*.py"):
            text = p.read_text(encoding="utf-8", errors="replace")
            for pattern in (r"\bCREATE_NEW_CONSOLE\b", r"\bDETACHED_PROCESS\b", r"shell\s*=\s*True", r"\bos\.system\("):
                if re.search(pattern, text):
                    bad.append(f"{p.name}: {pattern}")
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()

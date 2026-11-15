"""#322: a launcher Build opens no console windows and takes no focus (her report: a very large number of terminal windows for a split second).

Cause (by code): the launcher window runs under pythonw.exe, which has no console, so every console child it starts (powershell, python, git, winget, taskkill ...)
without CREATE_NO_WINDOW got a console window of its own (conhost / OpenConsole, a terminal window on Windows 11). Fix: tools/quiet_proc.py install() at the start of
launcher.cmd_gui adds CREATE_NO_WINDOW to every child; the children of a windowless console inherit that console, so the whole build tree is silent.
Measured with tools/window_watch.py (docs/archive/build/SILENT_BUILD_322.md). Run from tests/."""
import ast
import re
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import quiet_proc as qp  # noqa: E402

NO_WINDOW = 0x08000000
SCAN_DIRS = ("launcher", "tools")
SKIP = ("mapeditor", "net", "net_pc", "flycast-kit", "cc_shim", "site-packages")   # not on the launcher's build path (site-packages: the pip packages of the venvs under tools/bin, not our code) (the map editor is its own window program: it calls install() the same way)


def sources(suffixes=(".py",)):
    for base in SCAN_DIRS:
        for p in sorted((ROOT / base).rglob("*")):
            if p.suffix in suffixes and not any(part in SKIP for part in p.relative_to(ROOT).parts):
                yield p


class InstallTests(unittest.TestCase):
    def setUp(self):
        self.seen = []
        outer = self

        def fake_init(self_, *args, **kwargs):
            outer.seen.append((args, kwargs))
        patch = mock.patch.object(subprocess.Popen, "__init__", fake_init)
        patch.start()
        self.addCleanup(patch.stop)
        self.addCleanup(qp.uninstall)   # runs first (LIFO): the real Popen.__init__ goes back before the stand-in is removed

    def test_every_child_gets_the_flag(self):
        self.assertTrue(qp.install(force=True))
        subprocess.Popen(["powershell", "-NoProfile"])
        self.assertEqual(self.seen[0][1]["creationflags"], NO_WINDOW)
        self.assertNotIn("startupinfo", self.seen[0][1])   # a STARTUPINFO hide would hide the first window of a GUI child (the emulator)

    def test_a_callers_own_flags_are_kept_and_joined(self):
        qp.install(force=True)
        subprocess.Popen(["x"], creationflags=0x00000200)   # CREATE_NEW_PROCESS_GROUP
        subprocess.Popen(["x"], creationflags=qp.DETACHED_PROCESS)
        subprocess.Popen(["x"], creationflags=qp.CREATE_NEW_CONSOLE)
        self.assertEqual([kw["creationflags"] for _, kw in self.seen], [0x00000200 | NO_WINDOW, qp.DETACHED_PROCESS, qp.CREATE_NEW_CONSOLE])

    def test_idempotent_and_removable(self):
        self.assertTrue(qp.install(force=True))
        self.assertFalse(qp.install(force=True))   # patched once
        qp.uninstall()
        subprocess.Popen(["x"])
        self.assertNotIn("creationflags", self.seen[-1][1])

    def test_a_terminal_run_is_left_alone(self):
        with mock.patch.object(qp, "has_console", return_value=True), mock.patch.object(qp.os, "name", "nt"):
            self.assertFalse(qp.install())   # `dc-halo.bat build` in a terminal: its children share that console and its output stays visible
        subprocess.Popen(["x"])
        self.assertNotIn("creationflags", self.seen[-1][1])


class WiringTests(unittest.TestCase):
    def test_the_window_installs_it_before_anything_is_started(self):
        text = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        body = text[text.index("def cmd_gui(args):"):text.index("HELP = ")]
        self.assertIn('ROOT / "tools" / "quiet_proc.py"', body)
        self.assertIn("if quiet.is_file() and not GUI_HIDDEN:", body)   # tests build the window hidden and must not patch their own process
        self.assertIn("module.install()", body)
        self.assertLess(body.index("module.install()"), body.index("controller, view = sibling("))   # before the controller and the view exist

    def test_the_build_step_runner_still_starts_a_plain_popen(self):
        # the flag comes from install(), not from a per-call kwarg: the launcher's tests (and run_streaming's injected popen) keep their argument lists
        text = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        self.assertIn("def run_streaming(steps, env, emit, popen=subprocess.Popen,", text)


class ScanTests(unittest.TestCase):
    def test_no_child_asks_for_its_own_console_or_a_shell_window(self):
        bad = []
        for p in sources():
            text = p.read_text(encoding="utf-8", errors="replace")
            for pattern in (r"\bDETACHED_PROCESS\b", r"\bCREATE_NEW_CONSOLE\b", r"shell\s*=\s*True", r"\bos\.system\(", r"\bos\.popen\(", r"\bos\.spawn\w*\(",
                            r"['\"]cmd(\.exe)?['\"]\s*,\s*['\"]/c['\"]\s*,\s*['\"]start['\"]"):
                if re.search(pattern, text) and p.name not in ("quiet_proc.py", "test_quiet_proc_322.py"):
                    bad.append(f"{p.relative_to(ROOT)}: {pattern}")
        self.assertEqual(bad, [])

    def test_powershell_scripts_start_nothing_in_a_new_window(self):
        bad = []
        for p in sources((".ps1",)):
            for n, line in enumerate(p.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                if re.search(r"Start-Process", line, re.I) and not re.search(r"-NoNewWindow|-WindowStyle\s+Hidden|-Wait.*-NoNewWindow", line, re.I):
                    bad.append(f"{p.relative_to(ROOT)}:{n}: {line.strip()[:100]}")
        self.assertEqual(bad, [])

    def test_explicit_creationflags_are_only_the_hidden_flag(self):
        bad = []
        for p in sources():
            try:
                tree = ast.parse(p.read_text(encoding="utf-8"))
            except SyntaxError:
                continue
            for node in ast.walk(tree):
                if isinstance(node, ast.Call):
                    for kw in node.keywords:
                        if kw.arg == "creationflags":
                            shown = ast.unparse(kw.value)
                            if not re.search(r"CREATE_NO_WINDOW|0x08000000|134217728|NO_WINDOW|^flags$|^0$", shown):
                                bad.append(f"{p.relative_to(ROOT)}:{node.lineno}: creationflags={shown}")
        self.assertEqual(bad, [])

    def test_the_only_window_a_launcher_child_may_open_is_the_game(self):
        # launcher.py Play starts the emulator (a GUI program: its own window is the point); every other launcher child is a console program the window hides.
        text = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        popens = [m.start() for m in re.finditer(r"subprocess\.Popen\(", text)]
        for at in popens:
            line_start = text.rfind("\n", 0, at)
            context = text[max(0, line_start - 400):text.index("\n", at)]
            self.assertRegex(context, r"flycast_argv|\[str\(emu\)|popen\(|\[sys\.executable, str\(Path\(self\.L\.__file__\)", context)   # Play / the window restarting itself


@unittest.skipUnless(sys.platform == "win32", "Windows only")
class MeasuredTests(unittest.TestCase):
    def test_the_patched_probe_opens_no_terminal_window(self):
        import json
        out = subprocess.run([sys.executable, str(ROOT / "tools" / "window_watch.py"), "probe", "--quiet"], capture_output=True, text=True, timeout=120, creationflags=NO_WINDOW)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        report = json.loads(out.stdout.strip().splitlines()[-1])
        self.assertEqual(report["exit"], 0)
        self.assertEqual(report["terminal_windows"], 0, report)   # OpenConsole / WindowsTerminal: a console window of a child without CREATE_NO_WINDOW
        self.assertEqual(report["visible_windows"], 0, report)


if __name__ == "__main__":
    unittest.main()

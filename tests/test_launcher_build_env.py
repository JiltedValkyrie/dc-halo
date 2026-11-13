"""A fresh checkout builds: the launcher sets up the build Python and the host gcc before any long step, and build-game.ps1 bakes a10 when it is missing."""
import importlib.util
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_env_launcher", ROOT / "launcher/launcher.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)


class BuildPythonTests(unittest.TestCase):
    def test_without_a_venv_the_launchers_own_python_builds(self):
        with patch.object(launcher, "build_venv_python", return_value=Path(tempfile.gettempdir()) / "no-such-venv" / "python.exe"):
            self.assertEqual(launcher.build_python(), sys.executable)
            self.assertEqual(launcher.kos_env({}).get("PYTHON"), os.environ.get("PYTHON"))   # nothing is added without a venv

    def test_with_a_venv_every_step_and_build_game_use_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            py = Path(tmp) / "python.exe"
            py.touch()
            with patch.object(launcher, "build_venv_python", return_value=py):
                self.assertEqual(launcher.build_python(), str(py))
                self.assertEqual(launcher.kos_env({})["PYTHON"], str(py))
                self.assertEqual(launcher.kos_env({"PYTHON": "mine.exe"})["PYTHON"], "mine.exe")   # a configured PYTHON wins
                self.assertTrue(all(step[1][0] == str(py) for step in launcher.build_steps({})[:3]))

    def test_the_venv_lives_in_the_ignored_tools_bin(self):
        self.assertIn("tools", launcher.build_venv_python().parts)
        self.assertTrue((ROOT / ".gitignore").read_text(encoding="utf-8").count("tools/bin/") >= 1)


class PrepareTests(unittest.TestCase):
    def setUp(self):
        fresh = patch.object(launcher, "ensure_fresh_deps")   # tests/test_fresh_deps.py covers it; here no clone, no fetch
        fresh.start()
        self.addCleanup(fresh.stop)
        cap = patch.object(launcher, "cap_cores", return_value=1)   # tests/test_build_cores_314.py covers it; the test runner is never pinned
        cap.start()
        self.addCleanup(cap.stop)

    def test_missing_packages_install_without_a_question(self):
        ran = []
        with patch.object(launcher, "build_env_ready", side_effect=[False, True, True]), patch.object(launcher, "missing_build_deps", return_value=[]):
            launcher.prepare_build_env({}, lambda q: self.fail("Python setup must not ask"), lambda t: None, lambda argv: ran.append(argv) or 0)
        self.assertEqual(ran, [[sys.executable, str(launcher.BUILD_VENV_SETUP)]])

    def test_failed_install_stops_instead_of_using_partial_python(self):
        with patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher, "missing_build_deps") as deps:
            with self.assertRaisesRegex(RuntimeError, "setup failed"):
                launcher.prepare_build_env({}, lambda q: "n", lambda t: None, lambda argv: 1)
        deps.assert_not_called()

    def test_successful_installer_with_broken_import_still_stops(self):
        with patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher, "missing_build_deps") as deps:
            with self.assertRaisesRegex(RuntimeError, "still cannot load"):
                launcher.prepare_build_env({}, lambda q: "n", lambda t: None, lambda argv: 0)
        deps.assert_not_called()

    def test_existing_venv_missing_only_pymeshlab_gets_repaired(self):
        installed = False
        calls = []

        def probe(argv, **kwargs):
            return int(argv[-1] == "import pymeshlab" and not installed)

        def install(argv):
            nonlocal installed
            calls.append(argv)
            installed = True
            return 0

        with patch.object(Path, "is_file", return_value=True), patch.object(launcher.subprocess, "call", side_effect=probe), \
                patch.object(launcher, "missing_build_deps", return_value=[]):
            launcher.prepare_build_env({}, lambda q: self.fail("No package question"), lambda t: None, install)
        self.assertTrue(installed)
        self.assertEqual(calls, [[sys.executable, str(launcher.BUILD_VENV_SETUP)]])

    def test_noninteractive_cli_repairs_packages_before_build_steps(self):
        order = []
        with patch.object(launcher, "load", return_value={}), patch.object(launcher, "build_problem", return_value=None), \
                patch.object(launcher.sys.stdin, "isatty", return_value=False), \
                patch.object(launcher, "prepare_build_env", side_effect=lambda *a: order.append("setup")), \
                patch.object(launcher, "build_steps", side_effect=lambda c: order.append("steps") or []), \
                patch.object(launcher, "built_images", return_value=[]):
            self.assertEqual(launcher.cmd_build(None), 0)
        self.assertEqual(order, ["setup", "steps"])

    def test_cli_setup_failure_never_starts_bake(self):
        with patch.object(launcher, "load", return_value={}), patch.object(launcher, "build_problem", return_value=None), \
                patch.object(launcher, "prepare_build_env", side_effect=RuntimeError("setup failed")), \
                patch.object(launcher, "build_steps") as steps:
            self.assertEqual(launcher.cmd_build(None), 1)
        steps.assert_not_called()

    def test_a_ready_build_python_skips_the_pip_questions_but_not_gcc(self):
        asked = []
        deps = [("pip:Pillow", "Python package Pillow"), ("mingw-gcc", "the host gcc")]
        with patch.object(launcher, "build_env_ready", return_value=True), patch.object(launcher, "missing_build_deps", side_effect=[deps, deps[:1]]), \
                patch.object(launcher, "install_build_dep", side_effect=lambda name, *a: asked.append(name) or True):
            launcher.prepare_build_env({}, lambda q: "n", lambda t: None)   # after the offers only the pip row is left: the build Python has it
        self.assertEqual(asked, ["mingw-gcc"])

    def test_the_build_never_starts_with_a_prerequisite_still_missing(self):
        # #317: a declined or failed offer stops here with one line, not after a long step
        deps = [("ffmpeg", "FFmpeg")]
        with patch.object(launcher, "build_env_ready", return_value=True), patch.object(launcher, "missing_build_deps", return_value=deps), \
                patch.object(launcher, "install_build_dep", return_value=False):
            with self.assertRaisesRegex(RuntimeError, "The build needs FFmpeg. SETUP > Get missing tools"):
                launcher.prepare_build_env({}, lambda q: "n", lambda t: None)

    def test_gcc_is_offered_when_missing_and_pacman_installs_it(self):
        if os.name != "nt":
            self.skipTest("the host gcc dependency is a Windows (MinGW) one")
        with patch.object(launcher, "mingw_gcc_found", return_value=False), patch.object(launcher.shutil, "which", return_value="x"), \
                patch.object(launcher, "mkdcdisc_found", return_value=True):
            names = [n for n, _ in launcher.missing_build_deps({})]
        self.assertIn("mingw-gcc", names)
        calls = []
        with patch.object(launcher, "msys_bash", side_effect=lambda cmd, env=None: calls.append(cmd) or 0), \
                patch.object(launcher, "mingw_gcc_found", return_value=True):
            self.assertTrue(launcher.install_build_dep("mingw-gcc", {}, lambda q: "y", lambda t: None))
        self.assertIn("pacman -S --needed --noconfirm mingw-w64-x86_64-gcc", calls[0])
        with patch.object(launcher, "msys_bash") as bash:
            self.assertFalse(launcher.install_build_dep("mingw-gcc", {}, lambda q: "n", lambda t: None))
        bash.assert_not_called()


class FreshCheckoutTests(unittest.TestCase):
    def test_build_game_bakes_a10_when_it_is_missing_and_only_stages_otherwise(self):
        text = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertIn('assets_build\\a10\\campaign\\a10.dccp', text)
        self.assertIn('@("--map", "a10", "--stage-only")', text)
        self.assertIn('@("--map", "a10")', text)
        self.assertLess(text.index("--all --effort $BakeEffort"), text.index('@a10Args'))   # a10 last, alone, after every other map

    def test_build_game_exports_opence_source(self):   # PR #55 S2-2 (#65): mk/directory.mk stops the MP ELF without it
        text = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertIn("'^(KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT|OPENCE_SOURCE)=(.+)$'", text)
        self.assertIn("899219cc", (ROOT / "config" / "paths.example.cfg").read_text(encoding="utf-8"))

    def test_the_venv_tool_installs_what_requirements_txt_lists(self):
        spec2 = importlib.util.spec_from_file_location("setup_build_venv", ROOT / "tools" / "setup_build_venv.py")
        tool = importlib.util.module_from_spec(spec2)
        spec2.loader.exec_module(tool)
        listed = (ROOT / "requirements.txt").read_text(encoding="utf-8").lower()
        for module, package in tool.REQUIRED + tool.OPTIONAL:
            self.assertIn(package.split(">")[0].lower(), listed)
        listed_packages = {line.split(">")[0].strip().lower() for line in listed.splitlines()
                           if line.strip() and not line.lstrip().startswith("#")}
        self.assertEqual(listed_packages, {package.split(">")[0].lower() for _, package in tool.REQUIRED + tool.OPTIONAL})
        self.assertEqual({module for module, _ in tool.REQUIRED}, {module for module, _ in launcher.PY_REQUIREMENTS})
        self.assertEqual(tool.venv_python(), launcher.build_venv_python())

    def test_setup_installs_missing_pymeshlab_into_build_venv(self):
        spec2 = importlib.util.spec_from_file_location("setup_build_venv", ROOT / "tools" / "setup_build_venv.py")
        tool = importlib.util.module_from_spec(spec2)
        spec2.loader.exec_module(tool)
        with patch.object(Path, "is_file", return_value=True), patch.object(tool, "has", side_effect=lambda py, module: module != "pymeshlab"), \
                patch.object(tool.subprocess, "call", return_value=0) as install:
            self.assertEqual(tool.main(), 0)
        install.assert_called_once_with([str(tool.venv_python()), "-m", "pip", "install", "pymeshlab"])


if __name__ == "__main__":
    unittest.main()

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
    def test_a_declined_question_runs_nothing(self):
        ran = []
        with patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher, "missing_build_deps", return_value=[]):
            launcher.prepare_build_env({}, lambda q: "n", lambda t: None, lambda argv: ran.append(argv) or 0)
        self.assertEqual(ran, [])

    def test_a_yes_sets_up_the_build_python_through_the_given_runner(self):
        ran = []
        with patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher, "missing_build_deps", return_value=[]):
            launcher.prepare_build_env({}, lambda q: "y", lambda t: None, lambda argv: ran.append(argv) or 0)
        self.assertEqual(len(ran), 1)
        self.assertEqual(ran[0][1], str(launcher.BUILD_VENV_SETUP))

    def test_a_ready_build_python_skips_the_pip_questions_but_not_gcc(self):
        asked = []
        deps = [("pip:Pillow", "Python package Pillow"), ("mingw-gcc", "the host gcc")]
        with patch.object(launcher, "build_env_ready", return_value=True), patch.object(launcher, "missing_build_deps", return_value=deps), \
                patch.object(launcher, "install_build_dep", side_effect=lambda name, *a: asked.append(name) or True):
            launcher.prepare_build_env({}, lambda q: "n", lambda t: None)
        self.assertEqual(asked, ["mingw-gcc"])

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
        self.assertEqual(tool.venv_python(), launcher.build_venv_python())


if __name__ == "__main__":
    unittest.main()

"""#317 (her order 2026-11-12, "do it"): SETUP offers every prerequisite itself, one question each, and the build never starts with one missing:
MSYS2 (winget, default C:/msys64) plus one pacman line, the build Python (requirements.txt, Numba), FFmpeg with the PATH read again from the registry
(no relaunch), mkdcdisc built once MSYS2 is there, dc-halo.exe. No network here: winget, pacman and pip are fakes."""
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
import launcher  # noqa: E402


def msys_tree(root, packages, bash=True):
    local = root / "var" / "lib" / "pacman" / "local"
    local.mkdir(parents=True)
    for name in packages:
        (local / f"{name}-1.0-1").mkdir()
    if bash:
        (root / "usr" / "bin").mkdir(parents=True)
        (root / "usr" / "bin" / "bash.exe").write_bytes(b"")
    return root


class Msys2(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())

    def test_the_pacman_line_covers_the_build_and_mkdcdisc(self):
        for pkg in ("make", "git", "mingw-w64-x86_64-gcc", "mingw-w64-x86_64-meson", "mingw-w64-x86_64-ninja"):
            self.assertIn(pkg, launcher.MSYS2_PACKAGES)
        self.assertEqual(launcher.MKDCDISC_BUILD_PACKAGES, launcher.MSYS2_PACKAGES[3:])   # make, git, gcc are always needed

    def test_missing_packages_read_pacmans_database(self):
        root = msys_tree(self.tmp / "msys64", ["make", "git", "mingw-w64-x86_64-gcc", "mingw-w64-x86_64-gcc-libs"])
        with patch.object(launcher, "mkdcdisc_found", return_value=False):
            self.assertEqual(launcher.msys2_missing_packages(root), list(launcher.MKDCDISC_BUILD_PACKAGES))
        with patch.object(launcher, "mkdcdisc_found", return_value=True):   # a built mkdcdisc needs no meson / ninja
            self.assertEqual(launcher.msys2_missing_packages(root), [])
        with patch.object(launcher, "mkdcdisc_found", return_value=True):
            self.assertEqual(launcher.msys2_missing_packages(self.tmp / "none"), ["make", "git", "mingw-w64-x86_64-gcc"])

    def test_no_msys2_one_question_winget_then_pacman(self):
        root, asked, ran, pac = self.tmp / "msys64", [], [], []
        def fake_winget(argv):
            ran.append(argv)
            msys_tree(root, [])
            return 0
        with patch.object(launcher, "msys2_root", return_value=root), patch.object(launcher, "mkdcdisc_found", return_value=False), \
             patch.object(launcher.shutil, "which", return_value="winget"), patch.object(launcher, "refresh_path"), \
             patch.object(launcher, "msys_bash", side_effect=lambda cmd, env=None: pac.append(cmd) or 0), patch.object(launcher, "kos_env", return_value={}):
            launcher.winget.__defaults__ = (fake_winget,)
            try:
                launcher.install_msys2({}, lambda q: asked.append(q) or "y")
            finally:
                launcher.winget.__defaults__ = (launcher.subprocess.call,)
        self.assertEqual(len(asked), 1)   # one question covers MSYS2 and its packages
        self.assertIn("winget install MSYS2.MSYS2", asked[0])
        self.assertEqual(ran[0][:4], ["winget", "install", "--id", "MSYS2.MSYS2"])
        self.assertEqual(pac, ["pacman -S --needed --noconfirm " + " ".join(launcher.MSYS2_PACKAGES)])

    def test_declined_or_complete_does_nothing(self):
        root = msys_tree(self.tmp / "msys64", list(launcher.MSYS2_PACKAGES))
        with patch.object(launcher, "msys2_root", return_value=root), patch.object(launcher, "msys_bash") as bash:
            self.assertIsNone(launcher.install_msys2({}, lambda q: self.fail("nothing to ask")))
        bash.assert_not_called()
        empty = self.tmp / "empty"
        with patch.object(launcher, "msys2_root", return_value=empty), patch.object(launcher, "msys_bash") as bash, \
             patch.object(launcher.subprocess, "call") as call:
            launcher.install_msys2({}, lambda q: "n")
        bash.assert_not_called()
        call.assert_not_called()

    def test_failed_pacman_is_one_line(self):
        root = msys_tree(self.tmp / "msys64", ["make"])
        with patch.object(launcher, "msys2_root", return_value=root), patch.object(launcher, "mkdcdisc_found", return_value=True), \
             patch.object(launcher, "msys_bash", return_value=1), patch.object(launcher, "kos_env", return_value={}):
            with self.assertRaisesRegex(ValueError, "pacman stopped with exit code 1"):
                launcher.install_msys2({}, lambda q: "y")

    def test_build_never_starts_without_msys2(self):
        with patch.object(launcher, "msys2_missing_packages", return_value=["make", "git"]), patch.object(launcher.os, "name", "nt"):
            cfg = {"HALO_XISO": __file__, "HALO2_XISO": __file__, "KOS_BASE": str(self.tmp)}
            (self.tmp / "lib" / "dreamcast").mkdir(parents=True)
            (self.tmp / "lib" / "dreamcast" / "libkallisti.a").write_bytes(b"")
            self.assertIn("SETUP > Get missing tools", launcher.build_problem(cfg))


class Offers(unittest.TestCase):
    def test_setup_offers_msys2_first_then_python_then_ffmpeg_and_the_exe_last(self):
        with patch.object(launcher.os, "name", "nt"), patch.object(launcher, "msys2_missing_packages", return_value=["make"]), \
             patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher.shutil, "which", return_value=None), \
             patch.object(launcher, "emulator_exe", return_value=None), patch.object(launcher, "ROOT", Path(tempfile.mkdtemp())):
            names = [n for n, _ in launcher.missing_tools({})]
        self.assertEqual(names[:3], ["msys2", "build-python", "ffmpeg"])
        self.assertEqual(names[-1], "exe")
        self.assertLess(names.index("msys2"), names.index("kos"))       # the toolchain build needs MSYS2
        self.assertLess(names.index("msys2"), names.index("mkdcdisc"))  # mkdcdisc builds with MSYS2's meson
        for name in names:
            self.assertIn(name, launcher.INSTALLERS)

    def test_build_python_offer_runs_the_venv_setup_once(self):
        with patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher.subprocess, "call", return_value=0) as call:
            launcher.install_build_python({}, lambda q: "y")
        call.assert_called_once_with([sys.executable, str(launcher.BUILD_VENV_SETUP)])
        with patch.object(launcher, "build_env_ready", return_value=False), patch.object(launcher.subprocess, "call", return_value=1):
            with self.assertRaisesRegex(ValueError, "build Python setup failed"):
                launcher.install_build_python({}, lambda q: "y")
        self.assertIn("numba", (ROOT / "requirements.txt").read_text(encoding="utf-8"))

    def test_ffmpeg_offer_installs_with_winget_and_reads_the_new_path(self):
        ran = []
        with patch.object(launcher.shutil, "which", side_effect=lambda n: "winget" if n == "winget" else None), \
             patch.object(launcher, "refresh_path") as refresh:
            launcher.winget.__defaults__ = (lambda argv: ran.append(argv) or 0,)
            try:
                launcher.install_ffmpeg({}, lambda q: "y")
            finally:
                launcher.winget.__defaults__ = (launcher.subprocess.call,)
        self.assertEqual(ran[0][:4], ["winget", "install", "--id", "Gyan.FFmpeg"])
        refresh.assert_called_once()

    def test_no_winget_is_one_line(self):
        with patch.object(launcher.shutil, "which", return_value=None):
            with self.assertRaisesRegex(ValueError, "winget is not on this PC"):
                launcher.winget("Gyan.FFmpeg", "FFmpeg")

    def test_exe_offer_runs_the_builder(self):
        with patch.object(launcher, "ROOT", Path(tempfile.mkdtemp())), patch.object(launcher.subprocess, "call", return_value=0) as call:
            launcher.install_exe({}, lambda q: "y")
        call.assert_called_once_with([sys.executable, str(launcher.BUILD_LAUNCHER_EXE)])


class RegistryPath(unittest.TestCase):
    def test_machine_then_user_expanded_and_appended_once(self):
        values = {"HKEY_LOCAL_MACHINE": r"C:\Windows;%DCE_TEST_DIR%\bin", "HKEY_CURRENT_USER": r"C:\Users\me\ffmpeg\bin"}
        with patch.dict(os.environ, {"DCE_TEST_DIR": r"C:\tools", "PATH": r"C:\Windows"}):
            self.assertEqual(launcher.registry_path(lambda hive, key: values[hive]), r"C:\Windows;C:\tools\bin;C:\Users\me\ffmpeg\bin")
            launcher.refresh_path(lambda hive, key: values[hive])
            self.assertEqual(os.environ["PATH"], r"C:\Windows;C:\tools\bin;C:\Users\me\ffmpeg\bin")
            launcher.refresh_path(lambda hive, key: values[hive])   # twice: nothing doubles
            self.assertEqual(os.environ["PATH"].count("ffmpeg"), 1)


if __name__ == "__main__":
    unittest.main()

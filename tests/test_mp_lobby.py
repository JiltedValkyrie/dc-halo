"""DC menu/session lifecycle over two mock links; no gameplay/runtime claim."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class MpLobbyHost(unittest.TestCase):
    def run_lobby(self, flags, draw=False):
        if not CC:
            self.skipTest("needs a host compiler")
        include = Path(os.environ.get("SH4ZAM", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))) / "include"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "mp_lobby.exe"
            sources = ["menu.c", "lang.c", "controls.c", "map.c"]
            if draw:
                sources += ["menu_draw.c", "menu_widgets.c", "font.c", "video_costs.c"]
            tag = "mp_lobby_draw" if draw else "mp_lobby"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-Wundef",
                            "-DDCE_MULTIPLAYER=1", *flags, "-I", str(ROOT / "src"), "-I", str(include),
                            str(ROOT / "tests" / (tag + "_test.c")),
                            *(str(ROOT / "src" / name) for name in sources),
                            "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn(f"{tag}: 0 failures", result.stdout)
            if not draw:
                print(next(line for line in result.stdout.splitlines() if line.startswith("mp_lobby sizes:")))

    def test_menu_session_lifecycle(self):
        self.run_lobby([])

    def test_menu_session_dc_math_flags(self):
        self.run_lobby(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def test_shared_menu_components(self):
        self.run_lobby([], draw=True)

    def test_shared_menu_components_opence(self):   # a PC host's room: no ready wire, every name white (Gouache 11-30)
        self.run_lobby(["-DDCE_OPENCE=1"], draw=True)


if __name__ == "__main__":
    unittest.main()

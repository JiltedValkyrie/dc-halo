"""#264: the pop-up cards really cover the page's letters in the PVR's depth-sorted translucent list (tests/popup_layer_sort_test.c). test_popup_layer.py pins the source; this runs the real
menu_draw.c pop-ups (the three pause confirms, the FILTER note, the load error, the hop, the MULTIPLAYER failures) through a sink that carries the HUD's depths, sorts them like the list and
checks the painted order; the control run without the layer must show the b13 bleed-through, so the test cannot pass by drawing nothing."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SOURCES = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")


def self_env(cc):
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


class PopupLayerSort(unittest.TestCase):
    def run_build(self, define):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
        if not cc:
            self.skipTest("no gcc on PATH and no C:/msys64/mingw64/bin/gcc.exe")
        self.assertTrue((inc / "sh4zam/shz_sh4zam.h").exists(), "third_party/SH4DER-PVR/third_party/sh4zam is missing: the host tests need it")
        if not PACK.exists():
            self.skipTest("needs the font pack (python tools/assets/convert_fonts.py)")
        lift = re.search(r"#define HUD_POP_LIFT ([0-9.]+)f", (ROOT / "src/hud.h").read_text(encoding="utf-8")).group(1)
        crt = re.search(r"#define CRT_Z ([0-9.]+)f", (ROOT / "src/crt_filter.h").read_text(encoding="utf-8")).group(1)
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "popup_layer_sort_test.exe"
            subprocess.run([cc, *define, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/popup_layer_sort_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe)], check=True, env=self_env(cc))
            result = subprocess.run([str(exe), str(PACK), lift, crt], capture_output=True, text=True, env=self_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("popup_layer_sort_test: ok", result.stdout)
            return result.stdout

    def test_campaign_pause_and_title(self):
        out = self.run_build([])
        self.assertIn("pause RESTART CHECKPOINT", out)
        self.assertNotRegex(out, r"RESTART CHECKPOINT .*control without the layer: 0\)")   # the b13 draw really bled through

    def test_multiplayer_failure_cards(self):
        out = self.run_build(["-DDCE_MULTIPLAYER=1"])
        self.assertEqual(out.count("MULTIPLAYER failure"), 5)   # MENU_POP_JOIN, NET, HOST, LOST and CONNECTING (F-NET-STARTING-REFUSAL)


if __name__ == "__main__":
    unittest.main()

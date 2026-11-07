"""A failed level load is a pop-up with the whole text and an OK, not a cut footer line (her a30_a boot, 2026-10-25: "Level a30_a failed: Out of RAM: render buffers 11 K..."): tests/load_error_popup_test.c; main.c shows it."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SOURCES = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")

def self_env(cc):
    """the compiler's own folder first on PATH: msys gcc finds its cc1 and DLLs (a bare gcc.exe path run from a shell without msys on PATH exits 1 with no message)"""
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


MP_IF = ("#if DCE_MULTIPLAYER", "#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER")   # the MP ELF's two guard spellings (level.c, main.c)


def split_mp(text):
    """(campaign lines, MP-only lines) of a source: the lines between MP_IF and its own #else / #endif (nested #if counted) are the MP ELF's only."""
    campaign, mp, depth, other = [], [], 0, False
    for line in text.splitlines(keepends=True):
        head = line.lstrip()
        if depth:
            depth += head.startswith("#if") - head.startswith("#endif")
            if depth == 1 and head.startswith(("#else", "#elif")):
                other = True   # the campaign build's branch
            (mp if depth and not other else campaign).append(line)
            if not depth:
                other = False
        elif head.startswith(MP_IF):
            depth = 1
        else:
            campaign.append(line)
    return "".join(campaign), "".join(mp)


class LoadErrorPopupTests(unittest.TestCase):
    def test_popup_shows_the_whole_error_and_swallows_input(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)   # gcc not on PATH but msys is installed: use it, never skip silently
        inc = ROOT / "third_party/sh4zam/include"
        if not cc:
            self.skipTest("no gcc on PATH and no C:/msys64/mingw64/bin/gcc.exe")
        self.assertTrue((inc / "sh4zam/shz_sh4zam.h").exists(), "third_party/sh4zam is missing: the host tests need it")
        if not PACK.exists():
            self.skipTest("needs the font pack (python tools/assets/convert_fonts.py)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "load_error_popup_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/load_error_popup_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe)], check=True, env=self_env(cc))
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=self_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("load_error_popup_test: ok", result.stdout)

    def test_main_shows_it_after_a_failed_load(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        campaign, mp = split_mp(main)   # campaign unchanged; offline and online MP each report their own failed load
        popup = "menu_show_load_error(&menu,level_campaign_error())"
        routes = ((17, "level_multiplayer"), (20, "level_multiplayer_online"))
        self.assertEqual(mp.count(popup), len(routes))
        for action, loader in routes:
            with self.subTest(action=action):
                marker = "} else if(action==%d) {" % action
                self.assertIn(marker, mp)
                route = mp.split(marker, 1)[1].split("} else if(action==", 1)[0]
                self.assertEqual(route.count(popup), 1)
                self.assertIn("if(level_campaign_error()[0]) " + popup + ";", route)
                self.assertIn(loader + "(", route)
                self.assertLess(route.index(loader + "("), route.index(popup))
        main = campaign
        self.assertEqual(main.count("menu_show_load_error(&menu,level_campaign_error())"), 6)   # level_campaign, level_firefight, an OUTPOST contract (level_firefight_contract), the range (a level_firefight run) and level_theatre (the dev tool, RECORDINGS)
        self.assertIn("campaign_error[0] = 0;   /* first: no older", (ROOT / "src/level.c").read_text(encoding="utf-8"))   # level_firefight clears the old error before any early return
        self.assertNotIn("campaign_error", (ROOT / "src/menu_draw.h").read_text(encoding="utf-8"))   # the footer carries no error any more


if __name__ == "__main__":
    unittest.main()

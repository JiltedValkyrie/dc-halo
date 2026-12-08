"""F-THEATRE slice 2: RECORDINGS."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
HEADER = (ROOT / "src/settings.h").read_text(encoding="utf-8")


class Recordings(unittest.TestCase):
    def test_the_harness(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no gcc")
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-w", "-DHOST_SETTINGS", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/recordings_test.c"),
                            *[str(ROOT / "src" / s) for s in ("menu.c", "lang.c", "settings.c", "controls.c", "map.c", "video_costs.c")], "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_one_vmu_block(self):
        size = int(re.search(r"#define SETTINGS_SIZE (\d+)", HEADER).group(1))
        self.assertEqual(371, size)   # bytes 366-369 FISHING ROD (EXP), byte 365 SUBTITLES, 364 LANGUAGE (F-LANG-TABLE); bytes 334 ARMOUR, 335..342 NAME: UI-09, 343 FILTER (#155), 344 WEAPON SHAKE (#173), 345..360 FLASHLIGHT bindings (#276), 361-362 BRIGHTNESS / CONTRAST, 363 the SH4DER subset's On / Off byte
        self.assertEqual(499, 128 + size)   # vmu_pkg_build: 128 B header, no icon, no eyecatch
        self.assertLessEqual(128 + size, 512)

    def test_marked_at_the_campaign_movie_only(self):
        self.assertEqual(1, LEVEL.count("recording_mark(pause_menu->played,map_current(),scene)"))
        i = LEVEL.index("recording_mark(pause_menu->played"), LEVEL.index("if(theatre_scene>=0) {")
        self.assertGreater(i[0], i[1])
        self.assertGreater(LEVEL.index("if(event && event->type==CAMP_MOVIE) {\n            unsigned scene=event->arg"), i[1])
        self.assertLess(LEVEL.index("if(event && event->type==CAMP_MOVIE) {\n            unsigned scene=event->arg"), i[0])

    def test_rows_only_grow_at_the_end(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        body = menu[menu.index("const recording_t recordings[RECORDINGS] = {"):]
        body = body[:body.index("};")]
        rows = re.findall(r'\{ (\d+|RECORDING_NO_MAP), (\d+), "([^"]+)" \}', body)
        self.assertEqual(29, len(rows))
        self.assertEqual(("0", "0", "COVENANT ATTACK"), rows[0])   # bit 0
        self.assertEqual(("9", "1", "THE LONG WALK HOME (LEGENDARY)"), rows[27])
        self.assertEqual("CREDITS", rows[28][2])


if __name__ == "__main__":
    unittest.main()

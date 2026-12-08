"""src/cinematic.c cinematic_load takes every built map's cinematics.bin, cinematic_paths.bin and cinematic_vpaths.bin: a file the bake writes and the loader refuses ends the map at its first scene
(c10 title colour, d20 camera point with no field of view, d40 scene flag and countdown).  The scene's other loads need a boot."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
HIDE = getattr(subprocess, "CREATE_NO_WINDOW", 0)
MAIN = """#include <stdio.h>
#include "cinematic.h"
int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) { int r = cinematic_load(argv[i]); printf("%d %u\\n", r, cinematic_scene_count()); cinematic_unload(); }
    return 0;
}
"""


class BakedLoad(unittest.TestCase):
    def test_every_built_map_loads(self):
        files = [BUILD / m / "campaign/cinematics.bin" for m in MAPS]
        built = [f for f in files if f.exists()]
        if not built:
            self.skipTest("no built map")
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            main, exe = Path(d) / "main.c", Path(d) / "load.exe"
            main.write_text(MAIN, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(main), str(ROOT / "src/cinematic.c"), str(ROOT / "src/map.c"), "-lm", "-o", str(exe)],
                           check=True, creationflags=HIDE)
            out = subprocess.run([str(exe), *map(str, built)], check=True, capture_output=True, text=True, creationflags=HIDE).stdout.split("\n")
        for f, row in zip(built, out):
            result, scenes = row.split()
            self.assertEqual(result, "0", f)
            self.assertGreater(int(scenes), 0, f)

    def test_the_scene_load_names_its_failure(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('if(cinematic_load(NULL)<0) { campaign_fail("Cutscene file cinematics.bin failed");goto done; }', level)


if __name__ == "__main__":
    unittest.main()

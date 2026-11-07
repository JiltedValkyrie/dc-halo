"""#45 (Lead ruling 2026-11-07): the gameplay sound tier order of level.c load_level. d40 loads the units' chatter before the variety; every other map keeps
docs/archive/audio/AUDIO_TIERS.md's variety-then-chatter order. src/aica_tiers.h holds the rule (host-run here), level.c the order (source pins)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
D40 = ("d40a", "d40b", "d40c", "d40d", "d40e", "d40f", "d40g", "d40h", "d40_terrain", "d40_space")   # load_level's name is the BSP
MAPS = D40 + ("a10a", "a10b", "a30_a", "a50_exterior", "b30a", "b40_a", "c10_exteriora", "c20_1", "c40_c", "d20_muster", "x10hangar", "bloodgulch", "")

PROGRAM = r"""
#include <stdio.h>
#include "aica_tiers.h"
int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) printf("%s=%d\n", argv[i], map_tier_chatter_first(argv[i]));
    printf("null=%d\n", map_tier_chatter_first(NULL));
    return 0;
}
"""


class ChatterFirst(unittest.TestCase):
    def test_d40_only(self):
        if not CC:
            self.skipTest("needs a host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            src.write_text(PROGRAM, encoding="utf-8")
            subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), *MAPS], capture_output=True, text=True, check=True).stdout
        got = dict(line.split("=") for line in out.split())
        self.assertEqual({m for m, v in got.items() if v == "1"}, set(D40))

    def test_level_order(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        early = text.index("if (chatter_first) aivox_prepare_chatter(&aivox);")
        variety = text.index("for (unsigned i = 0; i < aica_variety_n; i++) preload_sound(aica_variety[i]);")
        late = text.index("if (campaign_mode && aivox.loaded && !chatter_first) aivox_prepare_chatter(&aivox);")
        self.assertLess(early, variety)   # d40: chatter, then the variety
        self.assertLess(variety, late)    # every other map: the variety, then the chatter (AUDIO_TIERS.md)
        self.assertEqual(text.count("aivox_prepare_chatter(&aivox);"), 2)
        self.assertIn("const int chatter_first = map_tier_chatter_first(name) && campaign_mode && aivox.loaded;", text)
        self.assertIn("sfx_resident_bytes() - aica_ally + aica_chat_early", text)   # the AICA TIERS row still counts the early chatter as chatter


if __name__ == "__main__":
    unittest.main()

"""#45 (Lead ruling 2026-11-07): the gameplay sound tier order of level.c load_level. d40, c10 (#93) and d20 (#111) load the units' chatter before the variety; every other map keeps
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
C10 = ("c10_interiora", "c10_interiorb", "c10_interiorc", "c10_interiord", "c10_exteriora", "c10_exteriorb")   # #93
D20 = ("d20_start", "d20_exterior", "d20_muster", "d20_hangar", "d20_control")   # #111: src/map.c maps[] d20 BSP names, the name load_level passes
MAPS = D40 + C10 + D20 + ("a10a", "a10b", "a30_a", "a50_exterior", "b30a", "b40_a", "c20_1", "c40_c", "x10hangar", "bloodgulch", "")

PROGRAM = r"""
#include <stdio.h>
#include "aica_tiers.h"
int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) printf("%s=%d%d\n", argv[i], map_tier_chatter_first(argv[i]), map_tier_allies_first(argv[i]));
    printf("null=%d%d\n", map_tier_chatter_first(NULL), map_tier_allies_first(NULL));
    return 0;
}
"""


def rules():
    """bsp -> (chatter_first, allies_first) from the compiled helper."""
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
        src.write_text(PROGRAM, encoding="utf-8")
        subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
        out = subprocess.run([str(exe), *MAPS, "a30_b", "a30_a_x", "a30", "c10_exteriora_x", "c10"], capture_output=True, text=True, check=True).stdout
    return {k: (v[0] == "1", v[1] == "1") for k, v in (line.split("=") for line in out.split())}


class ChatterFirst(unittest.TestCase):
    def test_d40_c10_d20_only(self):
        if not CC:
            self.skipTest("needs a host compiler")
        self.assertEqual({m for m, v in rules().items() if v[0]}, set(D40) | set(C10) | set(D20) | {"c10_exteriora_x", "c10"})   # #93: c10 too (prefix; the two probes are the allies rule's exact-name checks); #111: d20 too

    def test_d20_names_are_the_runtime_bsps(self):
        """#111: the d20 rule keys on the BSP name load_level has, not the map id ("d20"); pin D20 against src/map.c's d20 row."""
        row = next(line for line in (ROOT / "src/map.c").read_text(encoding="utf-8").splitlines() if line.lstrip().startswith('{ "d20",'))
        self.assertIn("{ " + ", ".join(f'"{n}"' for n in D20) + " }", row)

    def test_no_d20_flood_slack_row(self):
        """#111: the d20 40 KB Flood slack never bound on b6 (variety whole); the slack is the one default again."""
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertNotIn("flood_slack_table", text)
        self.assertIn("return bytes + flood + (flood ? FLOOD_RESERVE_SLACK : 0u);", text)

    def test_allies_first_a30_a_and_c10_exteriora_only(self):
        """#53: a30_a; #93 #94: c10_exteriora (exact names: not a30_b, not the c10 interiors, not a prefix match)."""
        if not CC:
            self.skipTest("needs a host compiler")
        self.assertEqual({m for m, v in rules().items() if v[1]}, {"a30_a", "c10_exteriora"})

    def test_allies_order(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        early = text.index("if (allies_first) { sfx_set_preload_headroom(0); aivox_prepare_allies(&aivox); sfx_set_preload_headroom(AICA_LAZY_HEADROOM); }")   # b4 a30_a: the lazy headroom refused v_bisenti with 76 KB free
        details = text.index("if (details_first) { sfx_set_preload_headroom(mp_mode ? 0u : AICA_DETAIL_HEADROOM); ambient_preload_details();")
        beds = text.index('ambient_init(name, map_file("sfx/ambient.bin"), cluster_at);')
        late = text.index("if (campaign_mode && aivox.loaded && !allies_first) aivox_prepare_allies(&aivox);")
        self.assertLess(beds, early)      # the beds stay first
        self.assertLess(early, details)   # a30_a: allies, then the details
        self.assertLess(details, late)    # every other map: unchanged
        self.assertEqual(text.count("aivox_prepare_allies(&aivox);"), 2)
        self.assertIn("const int allies_first = map_tier_allies_first(name) && campaign_mode && aivox.loaded;", text)
        self.assertIn("aica_ally - aica_ambd + aica_ally_early", text)   # the AICA TIERS row counts the early allies as T4a, not details
        self.assertIn("- aica_chat_early - aica_ally_early + aica_ambd - aica_var", text)

    def test_level_order(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        early = text.index("if (chatter_first) aivox_prepare_chatter(&aivox);")
        variety = text.index("for (unsigned i = 0; i < aica_variety_n && (!vcap || sfx_resident_bytes() - aica_first < vcap); i++) {")
        late = text.index("if (campaign_mode && aivox.loaded && !chatter_first) { sfx_set_preload_headroom(chatter_headroom_bytes()); aivox_prepare_chatter(&aivox); }")
        self.assertLess(early, variety)   # d40: chatter, then the variety
        self.assertLess(variety, late)    # every other map: the variety, then the chatter (AUDIO_TIERS.md)
        self.assertEqual(text.count("aivox_prepare_chatter(&aivox);"), 2)
        self.assertIn("const int chatter_first = map_tier_chatter_first(name) && campaign_mode && aivox.loaded;", text)
        self.assertIn("sfx_resident_bytes() - aica_ally + aica_chat_early", text)   # the AICA TIERS row still counts the early chatter as chatter
        # #53 #45 b13: c40's variety keeps 2 permutations a sound and stops at 40 KB (order unchanged), so its combat chatter fits
        self.assertIn('variety_cap_table[] = { { "c40", 4, 32 } };', text)   # b14: 40 KB left v_grunt_c 8 KB short; b16: v_jackal_c 13 KB, 12 KB room under the 48 KB headroom; #111 b3: 16 -> 4 KB so the carrier_boom fits
        self.assertIn("return r < 0 ? AICA_LAZY_HEADROOM : (uint32_t)variety_cap_table[r].chat_kb * 1024u;", text)   # every other map: chatter under the 48 KB headroom as before
        self.assertIn("if (vcap) preload_sound_n(aica_variety[i], VARIETY_CAP_PERMS);", text)
        self.assertIn("#define VARIETY_CAP_PERMS 2u", text)


if __name__ == "__main__":
    unittest.main()

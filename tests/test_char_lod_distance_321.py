"""#321: her ONE universal character LOD distance (editor profile key `character_lod_distance`, wu) baked into every map.bin (DCMI v3 pad word after plasma, 1/16 wu),
read once per map load into src/level.c actor_low_d2. 0 / absent = the default 12 wu, and then every byte is as before. Run from tests/."""
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
CC = shutil.which("gcc") or shutil.which("cc")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "map.h"
#define ACTOR_LOW_DISTANCE 12.0f
#define g_md (*(map_data_t *)map_data())   /* the real map.c's table: map_data_parse fills what actor_low_distance_set reads */
%s
static void blob(uint8_t *b, uint16_t lod) {   /* a v3 map.bin: the header the bake writes, then zeros */
    memset(b, 0, MAP_DATA_SIZE);
    memcpy(b, "DCMI", 4); b[4] = 3;
    float one = 1.0f; memcpy(b + 28, &one, 4); memcpy(b + 32, &one, 4);
    memcpy(b + 26, &lod, 2);
}
static int near_at(float d) { return d * d <= actor_low_d2; }   /* draw_models: auto_low when dist2 > actor_low_d2 */
int main(void) {
    static uint8_t b[MAP_DATA_SIZE];
    int bad = 0;
    blob(b, 0);
    if (map_data_parse(&g_md, b, sizeof(b)) || g_md.char_lod16 != 0) { puts("parse 0"); bad = 1; }
    actor_low_distance_set();
    if (!near_at(12.0f) || near_at(12.1f)) { puts("default 12 wu"); bad = 1; }
    blob(b, 24 * 16);   /* 24 wu */
    if (map_data_parse(&g_md, b, sizeof(b)) || g_md.char_lod16 != 384) { puts("parse 24"); bad = 1; }
    actor_low_distance_set();
    if (!near_at(24.0f) || near_at(24.1f)) { puts("24 wu"); bad = 1; }
    blob(b, 63); map_data_parse(&g_md, b, sizeof(b)); actor_low_distance_set();   /* under 4 wu: not a distance, the default */
    if (near_at(12.1f) || !near_at(12.0f)) { puts("floor"); bad = 1; }
    blob(b, 4081); map_data_parse(&g_md, b, sizeof(b)); actor_low_distance_set();   /* over 255 wu: the default */
    if (near_at(12.1f)) { puts("ceiling"); bad = 1; }
    memset(&g_md, 0, sizeof(g_md)); actor_low_distance_set();   /* no map.bin */
    if (!near_at(12.0f) || near_at(12.1f)) { puts("not loaded"); bad = 1; }
    if (!bad) puts("char lod ok");
    return bad;
}
"""


class CharLodRuntimeTests(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_parse_and_rule_on_the_host(self):
        level = read("src/level.c")
        start = level.index("static float actor_low_d2 = ")
        end = level.index("\n}\n", level.index("static void actor_low_distance_set(void) {")) + 3
        with tempfile.TemporaryDirectory() as t:
            c = Path(t) / "cl.c"
            c.write_text(HARNESS % level[start:end], encoding="utf-8")
            exe = Path(t) / "cl.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(c), str(ROOT / "src/map.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("char lod ok", out.stdout)

    def test_wiring(self):
        level = read("src/level.c")
        self.assertEqual(level.count("actor_low_distance_set();\n"), 2)   # both map_far sets (campaign start / the other load)
        self.assertIn("static void actor_low_distance_set(void);", level)
        self.assertNotIn("ACTOR_LOW_DISTANCE * ACTOR_LOW_DISTANCE;\n    ", level.replace("static float actor_low_d2 = ACTOR_LOW_DISTANCE * ACTOR_LOW_DISTANCE;\n", ""))
        self.assertEqual(len(re.findall(r"dist2 > ACTOR_LOW_DISTANCE", level)), 0)   # draw_models and the stats counter read actor_low_d2
        self.assertIn("memcpy(&out->char_lod16, b + 26, 2);", read("src/map.c"))
        self.assertIn("uint16_t char_lod16;", read("src/map.h"))


class CharLodBakeTests(unittest.TestCase):
    def setUp(self):
        import export_map_info as emi
        self.emi = emi
        self.info = dict(alpha=False, primary=1, primary_rounds=(2, 3), secondary=4, secondary_rounds=(5, 6), frag=2, plasma=2, health=1.0, shield=1.0,
                         hud_messages=7, hud_sounds=[1, 2, 3, 4, 5], far_clip=90.0)

    def test_value_zero_is_the_old_header_byte_for_byte(self):
        i = self.info
        old = struct.pack(self.emi.FORMAT, b"DCMI", self.emi.VERSION, int(i["alpha"]), i["primary"], *i["primary_rounds"], i["secondary"], *i["secondary_rounds"],
                          min(i["frag"], 255), min(i["plasma"], 255), 0, i["health"], i["shield"], i["hud_messages"], *i["hud_sounds"], i["far_clip"])   # b7's literal 0
        self.assertEqual(self.emi.pack_header(i), old)
        self.assertEqual(self.emi.pack_header({**i, "char_lod16": self.emi.char_lod16(0)}), old)
        self.assertEqual(self.emi.pack_header({**i, "char_lod16": self.emi.char_lod16(None)}), old)

    def test_a_value_changes_only_the_pad_word(self):
        base = self.emi.pack_header(self.info)
        blob = self.emi.pack_header({**self.info, "char_lod16": self.emi.char_lod16(24)})
        self.assertEqual(struct.unpack_from("<H", blob, 26)[0], 384)
        self.assertEqual(blob[:26] + blob[28:], base[:26] + base[28:])
        self.assertEqual(len(blob), len(base))

    def test_range(self):
        self.assertEqual(self.emi.char_lod16(4), 64)
        self.assertEqual(self.emi.char_lod16(255), 4080)
        self.assertEqual(self.emi.char_lod16(12.03), 192)
        for bad in (3.9, 256, -5):
            with self.assertRaises(ValueError):
                self.emi.char_lod16(bad)


if __name__ == "__main__":
    unittest.main()

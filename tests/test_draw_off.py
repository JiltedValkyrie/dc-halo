"""'Draw: off (still in game)' (Lead 2026-11-08, her request): a level placement the profile marks draw_off is baked as .pl byte 29 bit 6 (0x40), stays loaded and solid, and gameplay
never draws it (src/level.c PL_NO_DRAW, placement_t.nodraw, one skip in draw_models). A baked cutscene ignores it. OpenCE draws every object (render_objects.c render_object_list):
a Dreamcast draw-cost departure. Editor + convert + the C side, host tested; no game RAM / VRAM / AICA (one byte in the existing row, one byte of padding in placement_t)."""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))
import convert_placements as pl  # noqa: E402
import cutscene_profiles as cp  # noqa: E402
import test_placement_overrides as T  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class ProfileAndBake(unittest.TestCase):
    def test_flag_row_survives_alone_false_is_dropped_and_only_bit_6_is_set(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 2, 1675, (1, 2, 3), None, draw_off=True)
        self.assertEqual(profile["placements"], [{"kind": "machine", "block_index": 2, "model_tag": 1675, "pos": [1.0, 2.0, 3.0], "draw_off": True}])
        cp.set_placement_override(profile, "machine", 2, 1675, (1, 2, 3), None, draw_off=False)
        self.assertEqual(profile["placements"], [])                                   # on again with nothing else set: no row
        old = {"schema": 3, "actors": [], "spawns": [],
               "placements": [{"kind": "machine", "block_index": 2, "model_tag": 1, "pos": [0, 0, 0], "draw_off": False, "cull_distance": 5}]}
        self.assertNotIn("draw_off", cp.upgrade_profile(old)["placements"][0])        # a false flag is dropped
        self.assertEqual(cp.PL_NO_DRAW, 0x40)
        self.assertEqual(cp.pl_flags_byte(0, 0, no_draw=True), 0x40)
        self.assertEqual(cp.pl_flags_byte(2, 1, True, True, True), 2 | 1 << 2 | 0x10 | 0x20 | 0x40)   # the other bits are untouched
        self.assertEqual(cp.pl_flags_byte(1, 2), 0b1001)                              # default: bit 6 clear

    def test_bad_value_is_an_error(self):
        issues = []
        self.assertIsNone(cp._check_draw_off({"draw_off": "yes"}, "k", issues))
        self.assertEqual([i.code for i in issues], ["draw_off_invalid"])
        profile = cp.default_profile()
        profile["placements"] = [{"kind": "scenery", "block_index": 0, "model_tag": 100, "pos": [1, 1, 1], "draw_off": 1}]
        issues, _ = pl.apply_profile(T.records(), profile)
        self.assertEqual([i.code for i in issues], ["draw_off_invalid"])

    def test_a_door_cannot_be_drawn_off(self):
        door = "levels" + chr(92) + "a10" + chr(92) + "devices" + chr(92) + "doors" + chr(92) + "door small" + chr(92) + "door small"
        tube = "levels" + chr(92) + "a10" + chr(92) + "devices" + chr(92) + "cryotube" + chr(92) + "cryotube"
        self.assertTrue(cp.is_door_machine("machine", door))
        self.assertFalse(cp.is_door_machine("machine", tube))
        self.assertFalse(cp.is_door_machine("scenery", door))                        # only machines gate portals
        self.assertFalse(cp.is_door_machine("machine", None))
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 0, 200, (2, 2, 2), None, draw_off=True)
        issues, _ = pl.apply_profile(T.records(), profile, {200: door})
        self.assertEqual([i.code for i in issues], ["draw_off_door"])                 # the bake refuses it
        issues, _ = pl.apply_profile(T.records(), profile, {200: tube})
        self.assertEqual(issues, [])

    def test_the_row_bakes_bit_6_in_every_bsp_that_lists_it_and_nothing_else_moves(self):
        base_rows = T.records()
        pl.apply_profile(base_rows, None)
        base = pl.build_pl(base_rows, T.BOXES)
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 0, 200, (2, 2, 2), None, draw_off=True)
        rows = T.records()
        issues, _ = pl.apply_profile(rows, profile)
        self.assertEqual(issues, [])
        self.assertTrue(next(r for r in rows if r["id"] == "machine:0")["pl_nodraw"])
        files = pl.build_pl(rows, T.BOXES)
        hit = 0
        for short, packed in files.items():
            self.assertEqual(len(packed), len(base[short]))                            # row count unchanged
            for new, old in zip(packed, base[short]):
                self.assertEqual(len(new), 48)                                         # row size unchanged
                diff = [i for i in range(len(new)) if new[i] != old[i]]
                if diff:
                    hit += 1
                    self.assertEqual(diff, [29])                                       # byte 29 only
                    self.assertEqual(new[29] ^ old[29], 0x40)                          # bit 6 only
        listing = [s for s in files if any(struct.unpack_from("<I", p)[0] == 200 for p in files[s])]
        self.assertEqual(hit, len(listing))
        self.assertGreaterEqual(hit, 1)

    def test_shipped_draw_off_rows_are_only_ever_her_ticks_on_cryotube_machines(self):
        # the shipped Recommended Settings are HER saved file ("my file only"); the flag in it is hers (a10: machine:0, :2, :3, :7 at her 13:51 save), never the tool's
        for path in sorted((ROOT / "tools/mapeditor/recommended/profiles").glob("*.json")):
            raw = json.loads(path.read_text(encoding="utf-8"))
            for r in raw["placements"]:
                if r.get("draw_off"):
                    if (path.name, r["kind"], r["model_tag"]) == ("a30.json", "scenery", 29):
                        continue   # her 2026-11-22 save: the a30 crashed escape pod (pod_of_death) ticked Draw: off, removed for performance
                    self.assertEqual((path.name, r["kind"], r["model_tag"]), (path.name, "machine", 1675))


class LevelSource(unittest.TestCase):
    def test_define_matches_the_profile_bit(self):
        m = re.search(r"#define PL_NO_DRAW (0x[0-9a-fA-F]+)u", LEVEL)
        self.assertEqual(int(m.group(1), 16), cp.PL_NO_DRAW)

    def test_loader_reads_the_bit_into_the_row(self):
        self.assertIn("p->nodraw = (uint8_t)((r[29] & PL_NO_DRAW) != 0);", LEVEL)
        self.assertIn("at_rest, nodraw; uint16_t cull;", LEVEL)

    def test_one_skip_in_the_placement_draw_loop_gameplay_only(self):
        draw = LEVEL[LEVEL.index("static void draw_models(int translucent) {"):]
        draw = draw[:draw.index("\nstatic ", 10)]
        skip = "if(pl->nodraw && !cinema_mode) continue;"
        self.assertEqual(draw.count(skip), 1)
        self.assertLess(draw.index(skip), draw.index("placement_veil(pl)"))   # before the card / mesh choice, the device-posed path and every texture need
        self.assertLess(draw.index("cine_suppress_bsp_objects"), draw.index(skip))
        self.assertEqual(LEVEL.count("->nodraw"), 3)                          # the loader line, the skip and cine_sun_blocked
        self.assertIn("if (pl->hidden || pl->absent || (pl->nodraw && !cinema_mode)) continue;", LEVEL)   # cine_sun_blocked mirrors the skip (F-B10-SUN-NODRAW, #150)

    def test_collision_script_and_device_state_never_read_it(self):
        for head in ("static void add_object_collision(void) {", "static void apply_scripted_objects(void) {", "static void assign_script_names(uint32_t count) {"):
            text = LEVEL[LEVEL.index(head):]
            text = text[:text.index("\n}\n")]
            self.assertNotIn("nodraw", text, head)
        at = LEVEL.index("static int device_posed(")
        self.assertNotIn("nodraw", LEVEL[at:at + 800])


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
@FUNCS@
int main(void) {
    for (unsigned b = 0; b < 256; b++) {
        const uint8_t v = (uint8_t)b;
        printf("%u %u %u %u %u %u\n", b, placement_representation(v), placement_lod_byte(v), (v & PL_CINEMA_HIDDEN) != 0, (v & PL_AT_REST) != 0, (v & PL_NO_DRAW) != 0);
    }
    return 0;
}
"""


def body(text, head):
    start = text.index(head)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


class RealLevelHarness(unittest.TestCase):
    """The real level.c byte-29 decoders and flag macros compiled on the host: bit 6 changes nothing but the new flag, for all 256 byte values."""

    def test_bit_6_only_sets_the_draw_flag(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        defs = "\n".join(re.findall(r"^#define (?:PL_CINEMA_HIDDEN|PL_AT_REST|PL_NO_DRAW) .*$", LEVEL, re.M) + re.findall(r"^enum \{ PLACEMENT_LOD_AUTO.*$", LEVEL, re.M))
        funcs = "\n".join([defs, body(LEVEL, "static uint8_t placement_representation("), body(LEVEL, "static uint8_t placement_lod_byte(")])
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "h.c", Path(tmp) / "h.exe"
            src.write_text(HARNESS.replace("@FUNCS@", funcs), encoding="utf-8")
            build = subprocess.run([cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-o", str(exe), str(src)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr[-800:])
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split("\n")
        rows = {int(line.split()[0]): tuple(int(x) for x in line.split()[1:]) for line in out if line.strip()}
        self.assertEqual(len(rows), 256)
        for b in range(256):
            self.assertEqual(rows[b][:4], rows[b & ~0x40][:4], hex(b))      # representation, lod, cinema-hidden, at-rest: bit 6 changes none of them
            self.assertEqual(rows[b][3], int(bool(b & 0x20)), hex(b))       # at-rest is still bit 5
            self.assertEqual(rows[b][4], int(bool(b & 0x40)), hex(b))       # the new flag is bit 6 and nothing else


if __name__ == "__main__":
    unittest.main()
